/*
 * nxtbridge - gives the Fantom shim (fantom.dll in wine, or libnxtfantom natively) access to
 * LEGO NXT bricks on Linux: USB via libusb, Bluetooth via BlueZ (paired bricks, RFCOMM sockets)
 * or bound /dev/rfcommN ttys, or a mock NXT.
 * Listens on 127.0.0.1 only. Wire protocol: see nxt_proto.h (BRIDGE_*).
 */
#include "nxt_proto.h"
#include "mock_nxt.h"
#include "bluez.h"

#include <dbus/dbus.h>

#include <libusb.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

#define NXT_VID 0x0694
#define NXT_PID 0x0002
#define SAMBA_VID 0x03EB
#define SAMBA_PID 0x6124
#define EP_OUT 0x01
#define EP_IN  0x82
#define MAX_DEVS 32
#define MAX_BT 8
#define VERSION "nxtbridge 0.1"

static int verbose;
/* --idle-exit: connected clients and time of the last connect/disconnect */
static int n_clients;
static time_t last_activity;
static pthread_mutex_t clients_mu = PTHREAD_MUTEX_INITIALIZER;

static void client_count(int delta)
{
    pthread_mutex_lock(&clients_mu);
    n_clients += delta;
    last_activity = time(NULL);
    pthread_mutex_unlock(&clients_mu);
}
static libusb_context *usb;
static int use_usb = 1;
static const char *bt_paths[MAX_BT];
static int n_bt;
static int use_bluez = 1;
#define BT_CONNECT_TMO 10000
static mock_nxt *mock;
static const char *mock_resource = "USB0::0x0694::0x0002::00165300C0DE::RAW";

static void vlog(const char *fmt, ...)
{
    if (!verbose) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[nxtbridge] ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static void hexlog(const char *tag, const uint8_t *p, size_t n)
{
    if (verbose < 2) return;
    fprintf(stderr, "[nxtbridge] %s %zu:", tag, n);
    for (size_t i = 0; i < n; i++) fprintf(stderr, " %02x", p[i]);
    fputc('\n', stderr);
}

/* ------------------------------------------------------------- devices */
enum { D_MOCK = 1, D_USB, D_BT };

typedef struct {
    int used, type, refs;
    char resource[256];
    char bt_path[128];
    pthread_mutex_t lock;
    libusb_device_handle *uh;
    int fd;
} device;

static device devs[MAX_DEVS];
static pthread_mutex_t devs_lock = PTHREAD_MUTEX_INITIALIZER;

static int usb_serial(libusb_device *d, char *out, size_t cap)
{
    struct libusb_device_descriptor dd;
    if (libusb_get_device_descriptor(d, &dd)) return -1;
    libusb_device_handle *h;
    int r = libusb_open(d, &h);
    if (r) {
        fprintf(stderr, "[nxtbridge] cannot open NXT on bus %u addr %u: %s "
                "(install the udev rule from fantom-shim/udev/)\n",
                libusb_get_bus_number(d), libusb_get_device_address(d), libusb_strerror(r));
        return -1;
    }
    r = libusb_get_string_descriptor_ascii(h, dd.iSerialNumber, (unsigned char *)out, (int)cap);
    libusb_close(h);
    return r > 0 ? 0 : -1;
}

static libusb_device_handle *usb_open_serial(const char *serial)
{
    libusb_device **list;
    ssize_t n = libusb_get_device_list(usb, &list);
    libusb_device_handle *found = NULL;
    for (ssize_t i = 0; i < n && !found; i++) {
        struct libusb_device_descriptor dd;
        if (libusb_get_device_descriptor(list[i], &dd) || dd.idVendor != NXT_VID || dd.idProduct != NXT_PID) continue;
        char s[64] = "";
        if (usb_serial(list[i], s, sizeof s) || strcmp(s, serial)) continue;
        libusb_device_handle *h;
        if (libusb_open(list[i], &h)) continue;
        libusb_set_auto_detach_kernel_driver(h, 1);
        if (libusb_claim_interface(h, 0)) { libusb_close(h); continue; }
        found = h;
    }
    libusb_free_device_list(list, 1);
    return found;
}

/* --- Bluetooth: NXT packets are prefixed with a little-endian u16 length */
static int bt_open(const char *path)
{
    int fd = open(path, O_RDWR | O_NOCTTY);
    if (fd < 0) return -1;
    struct termios t;
    if (tcgetattr(fd, &t) == 0) { cfmakeraw(&t); tcsetattr(fd, TCSANOW, &t); }
    return fd;
}

static int read_timeout(int fd, uint8_t *p, size_t n, int tmo)
{
    while (n) {
        struct pollfd pf = { fd, POLLIN, 0 };
        int r = poll(&pf, 1, tmo);
        if (r <= 0) return -1;
        ssize_t k = read(fd, p, n);
        if (k <= 0) return -1;
        p += k; n -= (size_t)k;
    }
    return 0;
}

static int32_t bt_write(int fd, const uint8_t *p, size_t n)
{
    uint8_t buf[2 + BRIDGE_MAX_PAYLOAD];
    put_u16(buf, (uint16_t)n);
    memcpy(buf + 2, p, n);
    return write(fd, buf, n + 2) == (ssize_t)(n + 2) ? 0 : VI_ERROR_IO;
}

static int32_t bt_read(int fd, uint8_t *p, size_t cap, size_t *got, int tmo)
{
    uint8_t h[2];
    if (read_timeout(fd, h, 2, tmo)) return VI_ERROR_TMO;
    size_t n = get_u16(h);
    uint8_t buf[0x10000];
    if (read_timeout(fd, buf, n, tmo)) return VI_ERROR_TMO;
    *got = n < cap ? n : cap;
    memcpy(p, buf, *got);
    return 0;
}

/* --- generic packet I/O on a device (caller holds dev->lock) */
static int32_t dev_write(device *d, const uint8_t *p, size_t n)
{
    hexlog(">>", p, n);
    switch (d->type) {
    case D_MOCK: {
        uint8_t r[NXT_MAX_PACKET];
        size_t rn = mock_packet(mock, p, n, r);
        if (rn) mock_set_pending(mock, r, rn);
        return 0;
    }
    case D_USB: {
        int done = 0;
        int r = libusb_bulk_transfer(d->uh, EP_OUT, (unsigned char *)p, (int)n, &done, 2000);
        return r || done != (int)n ? VI_ERROR_IO : 0;
    }
    case D_BT:
        return bt_write(d->fd, p, n);
    }
    return VI_ERROR_IO;
}

static int32_t dev_read(device *d, uint8_t *p, size_t cap, size_t *got, int tmo)
{
    int32_t st = VI_ERROR_IO;
    *got = 0;
    switch (d->type) {
    case D_MOCK:
        *got = mock_take_pending(mock, p, cap);
        st = *got ? 0 : VI_ERROR_TMO;
        break;
    case D_USB: {
        uint8_t buf[NXT_MAX_PACKET];
        int done = 0;
        int r = libusb_bulk_transfer(d->uh, EP_IN, buf, sizeof buf, &done, (unsigned)tmo);
        if (r == LIBUSB_ERROR_TIMEOUT) { st = VI_ERROR_TMO; break; }
        if (r) break;
        *got = (size_t)done < cap ? (size_t)done : cap;
        memcpy(p, buf, *got);
        st = 0;
        break;
    }
    case D_BT:
        st = bt_read(d->fd, p, cap, got, tmo);
        break;
    }
    if (!st) hexlog("<<", p, *got);
    return st;
}

static device *dev_slot(const char *resource)
{
    for (int i = 0; i < MAX_DEVS; i++)
        if (devs[i].used && strcmp(devs[i].resource, resource) == 0) return &devs[i];
    for (int i = 0; i < MAX_DEVS; i++)
        if (!devs[i].used) {
            memset(&devs[i], 0, sizeof devs[i]);
            devs[i].used = 1;
            devs[i].fd = -1;
            pthread_mutex_init(&devs[i].lock, NULL);
            snprintf(devs[i].resource, sizeof devs[i].resource, "%s", resource);
            return &devs[i];
        }
    return NULL;
}

/* Bluetooth: ask each configured tty for its name/address, cache path by resource */
static void bt_scan(char *out, size_t cap)
{
    for (int i = 0; i < n_bt; i++) {
        int fd = bt_open(bt_paths[i]);
        if (fd < 0) { vlog("bt %s: %s", bt_paths[i], strerror(errno)); continue; }
        uint8_t cmd[2] = { NXT_SYSTEM_REPLY, NXT_SYS_GET_DEVICE_INFO }, r[NXT_MAX_PACKET];
        size_t got = 0;
        if (bt_write(fd, cmd, 2) || bt_read(fd, r, sizeof r, &got, 3000) || got < 33 || r[2]) {
            vlog("bt %s: no NXT answer", bt_paths[i]);
            close(fd);
            continue;
        }
        close(fd);
        char name[16] = "";
        memcpy(name, r + 3, 15);
        char res[256];
        snprintf(res, sizeof res, "BTH::%s::%02X:%02X:%02X:%02X:%02X:%02X::1", name,
                 r[18], r[19], r[20], r[21], r[22], r[23]);
        pthread_mutex_lock(&devs_lock);
        device *d = dev_slot(res);
        if (d) { d->type = D_BT; snprintf(d->bt_path, sizeof d->bt_path, "%s", bt_paths[i]); }
        pthread_mutex_unlock(&devs_lock);
        strncat(out, res, cap - strlen(out) - 2);
        strcat(out, "\n");
    }
}

/* Bluetooth: paired NXTs from BlueZ, resource "BTH::<name>::<address>::<rfcomm channel>" */
static void bluez_list(char *out, size_t cap)
{
    bt_nxt nx[16];
    int scanned = 0;
    int n = bluez_paired_nxts(nx, 16, &scanned);
    if (n < 0) { vlog("bluez: not available (no system bus or bluetoothd)"); return; }
    vlog("bluez: %d Bluetooth devices known, %d paired NXT", scanned, n);
    for (int i = 0; i < n; i++) {
        for (char *c = nx[i].name; *c; c++) if (*c == ':') *c = '_';
        char res[256];
        snprintf(res, sizeof res, "BTH::%.63s::%.17s::1", nx[i].name, nx[i].addr);
        if (strstr(out, res)) continue;          /* already listed via a tty */
        strncat(out, res, cap - strlen(out) - 2);
        strcat(out, "\n");
    }
}

/* Open a BTH resource that no configured tty serves: RFCOMM socket to its address. */
static device *bt_open_rfcomm(const char *resource, int32_t *st)
{
    char addr[18] = "";
    int ch = 1;
    const char *a = strstr(resource + 5, "::");             /* "BTH::<name>::<addr>::<ch>" */
    if (a) {
        a += 2;
        const char *e = strstr(a, "::");
        size_t len = e ? (size_t)(e - a) : strlen(a);
        if (len < sizeof addr) { memcpy(addr, a, len); addr[len] = 0; }
        if (e) ch = atoi(e + 2);
    }
    if (ch <= 0 || ch > 30) ch = 1;
    device *d = NULL;
    pthread_mutex_lock(&devs_lock);
    for (int i = 0; i < MAX_DEVS; i++)
        if (devs[i].used && devs[i].refs > 0 && strcmp(devs[i].resource, resource) == 0) d = &devs[i];
    if (d) d->refs++;
    pthread_mutex_unlock(&devs_lock);
    if (d) { vlog("open(%s) -> shared", resource); return d; }

    /* connecting can take seconds: don't hold devs_lock meanwhile */
    int fd = rfcomm_connect(addr, ch, BT_CONNECT_TMO);
    if (fd < 0) {
        fprintf(stderr, "[nxtbridge] bluetooth connect to %s channel %d failed: %s\n", addr, ch, strerror(errno));
        *st = VI_ERROR_RSRC_NFOUND;
        return NULL;
    }
    pthread_mutex_lock(&devs_lock);
    for (int i = 0; i < MAX_DEVS; i++)
        if (devs[i].used && strcmp(devs[i].resource, resource) == 0) d = &devs[i];
    if (!d) d = dev_slot(resource);
    if (!d) close(fd);
    else if (d->refs > 0) { close(fd); d->refs++; }     /* another client won the race */
    else { d->type = D_BT; d->bt_path[0] = 0; d->fd = fd; d->refs = 1; }
    pthread_mutex_unlock(&devs_lock);
    if (!d) *st = VI_ERROR_ALLOC;
    vlog("open(%s) -> %s", resource, d ? "ok (rfcomm)" : "no free slot");
    return d;
}

static void do_list(int kind, int search_bt, char *out, size_t cap)
{
    out[0] = 0;
    if (kind == 0 && mock) { strcat(out, mock_resource); strcat(out, "\n"); }
    if (use_usb) {
        libusb_device **list;
        ssize_t n = libusb_get_device_list(usb, &list);
        for (ssize_t i = 0; i < n; i++) {
            struct libusb_device_descriptor dd;
            if (libusb_get_device_descriptor(list[i], &dd)) continue;
            char res[256];
            if (kind == 0 && dd.idVendor == NXT_VID && dd.idProduct == NXT_PID) {
                char s[64] = "";
                if (usb_serial(list[i], s, sizeof s)) continue;
                snprintf(res, sizeof res, "USB0::0x0694::0x0002::%s::RAW", s);
            } else if (kind == 2 && dd.idVendor == SAMBA_VID && dd.idProduct == SAMBA_PID) {
                snprintf(res, sizeof res, "USB0::0x03EB::0x6124::%u-%u::RAW",
                         libusb_get_bus_number(list[i]), libusb_get_device_address(list[i]));
            } else continue;
            strncat(out, res, cap - strlen(out) - 2);
            strcat(out, "\n");
        }
        libusb_free_device_list(list, 1);
    }
    if (kind == 0 && search_bt) {
        bt_scan(out, cap);
        if (use_bluez) bluez_list(out, cap);
    }
    vlog("list(kind=%d, bt=%d) -> %s", kind, search_bt, *out ? out : "(none)\n");
}

static int bt_known(const char *resource)
{
    int known = 0;
    pthread_mutex_lock(&devs_lock);
    for (int i = 0; i < MAX_DEVS; i++)
        if (devs[i].used && devs[i].type == D_BT && devs[i].bt_path[0] && strcmp(devs[i].resource, resource) == 0) known = 1;
    pthread_mutex_unlock(&devs_lock);
    return known;
}

static device *do_open(const char *resource, int32_t *st)
{
    if (strncmp(resource, "BTH", 3) == 0 && !bt_known(resource)) {
        char tmp[BRIDGE_MAX_PAYLOAD] = "";
        bt_scan(tmp, sizeof tmp);   /* learn which tty belongs to this NXT */
        if (!bt_known(resource)) return bt_open_rfcomm(resource, st);
    }
    pthread_mutex_lock(&devs_lock);
    device *d = NULL;
    for (int i = 0; i < MAX_DEVS; i++)
        if (devs[i].used && strcmp(devs[i].resource, resource) == 0) d = &devs[i];
    if (d && d->refs > 0) { d->refs++; pthread_mutex_unlock(&devs_lock); return d; }
    if (mock && strcmp(resource, mock_resource) == 0) {
        d = dev_slot(resource);
        d->type = D_MOCK;
    } else if (strncmp(resource, "USB", 3) == 0) {
        char serial[64] = "";
        if (sscanf(resource, "USB%*[^:]::0x0694::0x0002::%63[^:]", serial) == 1) {
            libusb_device_handle *h = usb_open_serial(serial);
            if (h) { d = dev_slot(resource); d->type = D_USB; d->uh = h; }
        }
    } else if (strncmp(resource, "BTH", 3) == 0 && d && d->type == D_BT) {
        d->fd = bt_open(d->bt_path);
        if (d->fd < 0) d = NULL;
    } else {
        d = NULL;
    }
    if (d) d->refs = 1;
    pthread_mutex_unlock(&devs_lock);
    if (!d) *st = VI_ERROR_RSRC_NFOUND;
    vlog("open(%s) -> %s", resource, d ? "ok" : "not found");
    return d;
}

static void do_close(device *d)
{
    pthread_mutex_lock(&devs_lock);
    if (--d->refs == 0) {
        if (d->uh) { libusb_release_interface(d->uh, 0); libusb_close(d->uh); d->uh = NULL; }
        if (d->fd >= 0) { close(d->fd); d->fd = -1; }
        vlog("closed %s", d->resource);
    }
    pthread_mutex_unlock(&devs_lock);
}

/* ------------------------------------------------------------- server */
static int send_all(int s, const uint8_t *p, size_t n)
{
    while (n) { ssize_t r = send(s, p, n, MSG_NOSIGNAL); if (r <= 0) return -1; p += r; n -= (size_t)r; }
    return 0;
}
static int recv_all(int s, uint8_t *p, size_t n)
{
    while (n) { ssize_t r = recv(s, p, n, 0); if (r <= 0) return -1; p += r; n -= (size_t)r; }
    return 0;
}
static int reply(int s, int32_t st, const void *p, size_t n)
{
    uint8_t h[8];
    put_u32(h, (uint32_t)st);
    put_u32(h + 4, (uint32_t)n);
    return send_all(s, h, 8) || (n && send_all(s, p, n));
}

static void *client(void *arg)
{
    int s = (int)(intptr_t)arg;
    device *d = NULL;
    uint8_t req[BRIDGE_MAX_PAYLOAD + 1];
    for (;;) {
        uint8_t h[5];
        if (recv_all(s, h, 5)) break;
        uint32_t len = get_u32(h + 1);
        if (len > BRIDGE_MAX_PAYLOAD || (len && recv_all(s, req, len))) break;
        req[len] = 0;
        int32_t st = 0;
        switch (h[0]) {
        case BRIDGE_HELLO:
            reply(s, 0, VERSION, strlen(VERSION));
            break;
        case BRIDGE_LIST: {
            char out[BRIDGE_MAX_PAYLOAD];
            do_list(len > 1 ? req[1] : 0, len > 0 ? req[0] : 0, out, sizeof out);
            reply(s, 0, out, strlen(out));
            break;
        }
        case BRIDGE_OPEN:
            if (d) { reply(s, kStatusIllegalOperation, NULL, 0); break; }
            d = do_open((const char *)req, &st);
            reply(s, st, NULL, 0);
            break;
        case BRIDGE_XFER: {
            if (!d || len < 6) { reply(s, VI_ERROR_INV_OBJECT, NULL, 0); break; }
            uint32_t tmo = get_u32(req);
            int want = req[4];
            uint8_t r[BRIDGE_MAX_PAYLOAD];
            size_t got = 0;
            pthread_mutex_lock(&d->lock);
            st = dev_write(d, req + 5, len - 5);
            if (!st && want) st = dev_read(d, r, sizeof r, &got, (int)tmo);
            pthread_mutex_unlock(&d->lock);
            reply(s, st, r, got);
            break;
        }
        case BRIDGE_WRITE:
            if (!d) { reply(s, VI_ERROR_INV_OBJECT, NULL, 0); break; }
            pthread_mutex_lock(&d->lock);
            st = dev_write(d, req, len);
            pthread_mutex_unlock(&d->lock);
            reply(s, st, NULL, 0);
            break;
        case BRIDGE_READ: {
            if (!d || len < 8) { reply(s, VI_ERROR_INV_OBJECT, NULL, 0); break; }
            uint32_t cap = get_u32(req), tmo = get_u32(req + 4);
            uint8_t r[BRIDGE_MAX_PAYLOAD];
            size_t got = 0;
            if (cap > sizeof r) cap = sizeof r;
            pthread_mutex_lock(&d->lock);
            st = dev_read(d, r, cap, &got, (int)tmo);
            pthread_mutex_unlock(&d->lock);
            reply(s, st, r, got);
            break;
        }
        default:
            reply(s, VI_ERROR_INV_PARAMETER, NULL, 0);
        }
    }
    if (d) do_close(d);
    close(s);
    client_count(-1);
    return NULL;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: nxtbridge [-p PORT] [--mock] [--no-usb] [--no-bt] [--bt /dev/rfcommN]... [--idle-exit SECS] [-v|-vv]\n"
        "  -p PORT     TCP port on 127.0.0.1 (default %d, or $NXTBRIDGE_PORT)\n"
        "  --mock      add a simulated NXT (in-memory flash)\n"
        "  --no-usb    don't scan USB\n"
        "  --no-bt     don't look for paired NXTs in BlueZ\n"
        "  --bt TTY    NXT reachable via a bound rfcomm tty (repeatable; usually not needed)\n"
        "  --idle-exit SECS  exit after SECS without any connected client\n"
        "              (used when fantom.dll starts the bridge by itself)\n"
        "  -v / -vv    log requests / log packets\n", NXTBRIDGE_DEFAULT_PORT);
}

int main(int argc, char **argv)
{
    int idle_exit = 0;
    int port = getenv("NXTBRIDGE_PORT") ? atoi(getenv("NXTBRIDGE_PORT")) : NXTBRIDGE_DEFAULT_PORT;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--mock")) mock = mock_new("MockNXT");
        else if (!strcmp(argv[i], "--no-usb")) use_usb = 0;
        else if (!strcmp(argv[i], "--no-bt")) use_bluez = 0;
        else if (!strcmp(argv[i], "--bt") && i + 1 < argc && n_bt < MAX_BT) bt_paths[n_bt++] = argv[++i];
        else if (!strcmp(argv[i], "--idle-exit") && i + 1 < argc) idle_exit = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "-vv")) verbose = 2;
        else { usage(); return 2; }
    }
    if (use_usb && libusb_init(&usb)) { fprintf(stderr, "libusb_init failed, USB disabled\n"); use_usb = 0; }
    signal(SIGPIPE, SIG_IGN);
    dbus_threads_init_default();

    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 16)) {
        perror("nxtbridge: bind/listen");
        return 1;
    }
    fprintf(stderr, "%s listening on 127.0.0.1:%d (usb:%s, bluez:%s, bt ttys:%d, mock:%s)\n", VERSION, port,
            use_usb ? "on" : "off", use_bluez ? "on" : "off", n_bt, mock ? "on" : "off");
    last_activity = time(NULL);
    for (;;) {
        if (idle_exit > 0) {
            struct pollfd pf = { .fd = ls, .events = POLLIN };
            int r = poll(&pf, 1, 1000);
            if (r == 0) {
                pthread_mutex_lock(&clients_mu);
                int idle = n_clients == 0 && time(NULL) - last_activity >= idle_exit;
                pthread_mutex_unlock(&clients_mu);
                if (idle) { fprintf(stderr, "nxtbridge: idle for %ds, exiting\n", idle_exit); break; }
                continue;
            }
            if (r < 0) { if (errno == EINTR) continue; perror("poll"); break; }
        }
        int c = accept(ls, NULL, NULL);
        if (c < 0) { if (errno == EINTR) continue; perror("accept"); break; }
        setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        pthread_t t;
        client_count(+1);
        if (pthread_create(&t, NULL, client, (void *)(intptr_t)c) == 0) pthread_detach(t);
        else { close(c); client_count(-1); }
    }
    return 0;
}
