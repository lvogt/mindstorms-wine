/* Bluetooth helpers for nxtbridge: paired-NXT discovery via BlueZ (D-Bus) and RFCOMM sockets.
 * No libbluetooth needed: the RFCOMM socket address is declared here (it is kernel ABI). */
#include "bluez.h"

#include <dbus/dbus.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef AF_BLUETOOTH
#  define AF_BLUETOOTH 31
#endif
#define BTPROTO_RFCOMM 3

struct sockaddr_rc_ {
    sa_family_t rc_family;
    uint8_t rc_bdaddr[6];    /* little endian: last byte of the printed address first */
    uint8_t rc_channel;
};

/* NXT: class of device = major "toy" (0x08), minor "robot" (0x01) */
#define NXT_COD      0x0804
#define COD_MASK     0x1ffc
#define LEGO_OUI     "00:16:53"

static int parse_addr(const char *s, uint8_t le[6])
{
    unsigned b[6];
    if (sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) return -1;
    for (int i = 0; i < 6; i++) le[i] = (uint8_t)b[5 - i];
    return 0;
}

int rfcomm_connect(const char *addr, int channel, int timeout_ms)
{
    struct sockaddr_rc_ a;
    memset(&a, 0, sizeof a);
    a.rc_family = AF_BLUETOOTH;
    a.rc_channel = (uint8_t)channel;
    if (parse_addr(addr, a.rc_bdaddr)) { errno = EINVAL; return -1; }
    int fd = socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_CLOEXEC, BTPROTO_RFCOMM);
    if (fd < 0) return -1;
    int fl = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        if (errno != EINPROGRESS) { int e = errno; close(fd); errno = e; return -1; }
        struct pollfd pf = { fd, POLLOUT, 0 };
        int r = poll(&pf, 1, timeout_ms);
        int err = 0;
        socklen_t len = sizeof err;
        if (r <= 0) err = r == 0 ? ETIMEDOUT : errno;
        else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len)) err = errno;
        if (err) { close(fd); errno = err; return -1; }
    }
    fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    return fd;
}

/* ---- D-Bus: org.bluez GetManagedObjects -> a{oa{sa{sv}}} */
static const char *variant_str(DBusMessageIter *v)
{
    const char *s = NULL;
    if (dbus_message_iter_get_arg_type(v) == DBUS_TYPE_STRING) dbus_message_iter_get_basic(v, &s);
    return s;
}

/* Read the properties dict a{sv} of an org.bluez.Device1 interface. */
static void device_props(DBusMessageIter *dict, bt_nxt *dev, int *paired, unsigned *cod)
{
    DBusMessageIter e;
    for (dbus_message_iter_recurse(dict, &e); dbus_message_iter_get_arg_type(&e) == DBUS_TYPE_DICT_ENTRY;
         dbus_message_iter_next(&e)) {
        DBusMessageIter kv, v;
        const char *key;
        dbus_message_iter_recurse(&e, &kv);
        dbus_message_iter_get_basic(&kv, &key);
        dbus_message_iter_next(&kv);
        dbus_message_iter_recurse(&kv, &v);
        int t = dbus_message_iter_get_arg_type(&v);
        const char *s;
        if (!strcmp(key, "Address") && (s = variant_str(&v))) snprintf(dev->addr, sizeof dev->addr, "%s", s);
        else if (!strcmp(key, "Name") && (s = variant_str(&v))) snprintf(dev->name, sizeof dev->name, "%s", s);
        else if (!strcmp(key, "Alias") && !dev->name[0] && (s = variant_str(&v))) snprintf(dev->name, sizeof dev->name, "%s", s);
        else if (!strcmp(key, "Paired") && t == DBUS_TYPE_BOOLEAN) { dbus_bool_t b; dbus_message_iter_get_basic(&v, &b); *paired = b; }
        else if (!strcmp(key, "Class") && t == DBUS_TYPE_UINT32) { dbus_uint32_t c; dbus_message_iter_get_basic(&v, &c); *cod = c; }
    }
}

int bluez_paired_nxts(bt_nxt *out, int max, int *scanned)
{
    DBusError err;
    dbus_error_init(&err);
    DBusConnection *c = dbus_bus_get_private(DBUS_BUS_SYSTEM, &err);
    if (!c) { dbus_error_free(&err); return -1; }
    dbus_connection_set_exit_on_disconnect(c, FALSE);
    DBusMessage *m = dbus_message_new_method_call("org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                                                  "GetManagedObjects");
    DBusMessage *r = m ? dbus_connection_send_with_reply_and_block(c, m, 3000, &err) : NULL;
    if (m) dbus_message_unref(m);
    int n = -1, total = 0;
    DBusMessageIter top, objs;
    if (r && dbus_message_iter_init(r, &top) && dbus_message_iter_get_arg_type(&top) == DBUS_TYPE_ARRAY) {
        n = 0;
        /* objects: a{o a{s a{sv}}} */
        for (dbus_message_iter_recurse(&top, &objs); dbus_message_iter_get_arg_type(&objs) == DBUS_TYPE_DICT_ENTRY;
             dbus_message_iter_next(&objs)) {
            DBusMessageIter oe, ifaces, ie;
            dbus_message_iter_recurse(&objs, &oe);
            dbus_message_iter_next(&oe);                 /* skip object path */
            dbus_message_iter_recurse(&oe, &ifaces);
            for (ie = ifaces; dbus_message_iter_get_arg_type(&ie) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&ie)) {
                DBusMessageIter kv;
                const char *iface;
                dbus_message_iter_recurse(&ie, &kv);
                dbus_message_iter_get_basic(&kv, &iface);
                if (strcmp(iface, "org.bluez.Device1")) continue;
                dbus_message_iter_next(&kv);
                bt_nxt dev;
                memset(&dev, 0, sizeof dev);
                int paired = 0;
                unsigned cod = 0;
                device_props(&kv, &dev, &paired, &cod);
                total++;
                int is_nxt = !strncasecmp(dev.addr, LEGO_OUI, 8) || (cod & COD_MASK) == NXT_COD;
                if (paired && is_nxt && dev.addr[0] && n < max) out[n++] = dev;
            }
        }
    }
    if (r) dbus_message_unref(r);
    dbus_error_free(&err);
    dbus_connection_close(c);
    dbus_connection_unref(c);
    if (scanned) *scanned = total;
    return n;
}
