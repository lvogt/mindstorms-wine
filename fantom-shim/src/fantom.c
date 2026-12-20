/*
 * Open re-implementation of LEGO's Fantom C API (fantom.dll / nFANTOM100_*), as used by
 * LEGO MINDSTORMS NXT-G 2.x. Builds as a Windows DLL (for wine) or as a native library.
 *
 * Conventions copied from fantom.dll 1.2 (verified by disassembly):
 *  - every call first reads *status; if it already holds an error (< 0) the call does nothing
 *  - unknown object handles give VI_ERROR_INV_OBJECT
 *  - sendDirectCommand: caller's buffer starts at the opcode; the 0x00/0x80 type byte is
 *    prepended here; the reply is returned without its leading 0x02 byte; no status mapping
 *  - NXT reply status bytes map via nxt_fw_status()
 *  - positive status values are warnings
 * Argument orders follow the public Fantom SDK (arity cross-checked against fantom.dll).
 */
#include "nxt_proto.h"
#include "link.h"
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#ifdef _WIN32
#  include <windows.h>
#  define FANTOM_API __declspec(dllexport)
#  define CALLCONV __cdecl
typedef CRITICAL_SECTION fmutex;
static void fm_init(fmutex *m) { InitializeCriticalSection(m); }
static void fm_lock(fmutex *m) { EnterCriticalSection(m); }
static void fm_unlock(fmutex *m) { LeaveCriticalSection(m); }
static void fm_free(fmutex *m) { DeleteCriticalSection(m); }
#else
#  include <pthread.h>
#  define FANTOM_API __attribute__((visibility("default")))
#  define CALLCONV
typedef pthread_mutex_t fmutex;
static void fm_init(fmutex *m) { pthread_mutex_init(m, NULL); }
static void fm_lock(fmutex *m) { pthread_mutex_lock(m); }
static void fm_unlock(fmutex *m) { pthread_mutex_unlock(m); }
static void fm_free(fmutex *m) { pthread_mutex_destroy(m); }
#endif

typedef int32_t ViStatus;
typedef uint16_t ViBoolean;
typedef uint32_t ViUInt32;
typedef uint8_t ViUInt8;
typedef uint8_t ViByte;
typedef char ViChar;

#define RESOURCE_LEN 256
#define DEFAULT_TMO 5000u

/* ------------------------------------------------------------------ logging */
static int log_level = -1;
static FILE *log_fp;
static void flog(const char *fmt, ...)
{
    if (log_level < 0) {
        const char *e = shim_setting("log");
        log_level = (e && *e) ? 1 : 0;
        if (log_level) {
            log_fp = (strcmp(e, "1") == 0 || strcmp(e, "stderr") == 0) ? stderr : fopen(e, "a");
            if (!log_fp) log_fp = stderr;
        }
    }
    if (!log_level) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(log_fp, "[fantom] ");
    vfprintf(log_fp, fmt, ap);
    fputc('\n', log_fp);
    fflush(log_fp);
    va_end(ap);
}

/* ------------------------------------------------------------ object registry */
enum otype { T_ITER = 1, T_NXT, T_FILE, T_FILEITER, T_MODULE, T_MODITER, T_LISTENER };

typedef struct nxt_obj {
    nxt_link *link;
    char resource[RESOURCE_LEN];
    fmutex lock;
} nxt_obj;

typedef struct {
    char *list;       /* newline separated resources */
    char **items;
    size_t count, pos;
} iter_obj;

typedef struct {
    nxt_obj *nxt;
    char name[NXT_NAME_LEN];
    uint8_t handle;   /* 0xff = closed */
    uint32_t size, avail;
    int writing;
} file_obj;

typedef struct {
    nxt_obj *nxt;
    uint8_t handle;   /* 0xff = exhausted */
    char name[NXT_NAME_LEN];
    uint32_t size;
} fileiter_obj;

typedef struct {
    nxt_obj *nxt;
    char name[NXT_NAME_LEN];
    uint32_t id, size, iomap_size;
} module_obj;

typedef struct {
    nxt_obj *nxt;
    uint8_t handle;
    module_obj cur;
} moditer_obj;

#define MAX_OBJS 1024
static struct { void *p; int t; } objs[MAX_OBJS];
static fmutex reg_lock;
static int reg_ready;
#ifdef _WIN32
static INIT_ONCE reg_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK reg_init_cb(PINIT_ONCE o, PVOID p, PVOID *c) { (void)o; (void)p; (void)c; fm_init(&reg_lock); reg_ready = 1; return TRUE; }
static void reg_init(void) { InitOnceExecuteOnce(&reg_once, reg_init_cb, NULL, NULL); }
#else
static pthread_once_t reg_once = PTHREAD_ONCE_INIT;
static void reg_init_cb(void) { fm_init(&reg_lock); reg_ready = 1; }
static void reg_init(void) { pthread_once(&reg_once, reg_init_cb); }
#endif

static void *reg_add(void *p, int t)
{
    reg_init();
    fm_lock(&reg_lock);
    for (int i = 0; i < MAX_OBJS; i++)
        if (!objs[i].p) { objs[i].p = p; objs[i].t = t; fm_unlock(&reg_lock); return p; }
    fm_unlock(&reg_lock);
    return NULL;
}
static int reg_has(const void *p, int t)
{
    if (!p) return 0;
    reg_init();
    fm_lock(&reg_lock);
    int ok = 0;
    for (int i = 0; i < MAX_OBJS; i++)
        if (objs[i].p == p && objs[i].t == t) { ok = 1; break; }
    fm_unlock(&reg_lock);
    return ok;
}
static void reg_del(const void *p)
{
    reg_init();
    fm_lock(&reg_lock);
    for (int i = 0; i < MAX_OBJS; i++)
        if (objs[i].p == p) { objs[i].p = NULL; objs[i].t = 0; }
    fm_unlock(&reg_lock);
}

/* status helpers: emulate "error in -> skip" */
#define ENTER(st, ret) do { flog("> %s", __func__); if (!(st) || *(st) < 0) { flog("%s: skipped, status in = %d", __func__, (st) ? *(st) : 0); return ret; } } while (0)
#define CHECK(obj, type, st, ret) do { if (!reg_has(obj, type)) { flog("%s: invalid handle %p", __func__, (void *)(obj)); *(st) = VI_ERROR_INV_OBJECT; return ret; } } while (0)
static void set_status(ViStatus *st, ViStatus v)
{
    /* errors always win; warnings only overwrite success */
    if (v < 0 || (v > 0 && *st == 0)) *st = v;
}

/* ----------------------------------------------------------- transactions */
/* Send a system/direct command expecting a reply; validates reply header and maps status.
 * Returns reply length (incl. 0x02, opcode, status) or 0 on error. */
static size_t nxt_cmd(nxt_obj *n, const uint8_t *cmd, size_t len, uint8_t *reply, size_t cap,
                      uint32_t tmo, ViStatus *st)
{
    size_t got = 0;
    fm_lock(&n->lock);
    int32_t r = link_xfer(n->link, cmd, len, 1, reply, cap, &got, tmo);
    fm_unlock(&n->lock);
    flog("  cmd %02x %02x len=%zu -> link %d, reply %zu bytes, nxt status %#04x", cmd[0], cmd[1], len, r, got, got > 2 ? reply[2] : 0xff);
    if (r) { set_status(st, r); return 0; }
    if (got < 3 || reply[0] != NXT_REPLY || reply[1] != cmd[1]) {
        set_status(st, kStatusCommandMismatch);
        return 0;
    }
    if (reply[2]) { set_status(st, nxt_fw_status(reply[2])); return 0; }
    return got;
}

static int valid_name(const char *s) { return s && *s && strlen(s) < NXT_NAME_LEN; }
static void put_name(uint8_t *dst, const char *s) { memset(dst, 0, NXT_NAME_LEN); strncpy((char *)dst, s, NXT_NAME_LEN - 1); }
static void copy_out(char *dst, const char *src, size_t cap) { if (dst) { strncpy(dst, src, cap - 1); dst[cap - 1] = 0; } }

/* ================================================================ iterator */
static iter_obj *iter_new(int kind, int search_bt, ViStatus *st)
{
    iter_obj *it = calloc(1, sizeof *it);
    if (!it) { set_status(st, VI_ERROR_ALLOC); return NULL; }
    it->list = calloc(1, 8192);
    int32_t r = link_list(kind, search_bt, it->list, 8192);
    if (r) set_status(st, r);
    size_t cap = 16;
    it->items = calloc(cap, sizeof(char *));
    for (char *s = strtok(it->list, "\n"); s; s = strtok(NULL, "\n")) {
        if (!*s) continue;
        if (it->count == cap) it->items = realloc(it->items, (cap *= 2) * sizeof(char *));
        it->items[it->count++] = s;
    }
    if (!it->count) set_status(st, kStatusNoMoreItemsFound);
    return reg_add(it, T_ITER);
}

FANTOM_API void *CALLCONV nFANTOM100_createNXTIterator(ViBoolean searchBluetooth, ViUInt32 btSearchTimeout, ViStatus *status)
{
    flog("createNXTIterator(bt=%u, tmo=%u)", searchBluetooth, btSearchTimeout);
    ENTER(status, NULL);
    return iter_new(0, searchBluetooth != 0, status);
}

FANTOM_API void *CALLCONV nFANTOM100_createNXTIteratorWithSearchFlags(ViUInt32 searchFlags, ViUInt32 btSearchTimeout, ViUInt32 unused, ViStatus *status)
{
    (void)unused;
    flog("createNXTIteratorWithSearchFlags(flags=%#x, tmo=%u)", searchFlags, btSearchTimeout);
    ENTER(status, NULL);
    return iter_new(0, (searchFlags & 1) != 0, status);
}

FANTOM_API void CALLCONV nFANTOM100_destroyNXTIterator(void *iter, ViStatus *status)
{
    flog("destroyNXTIterator(%p)", iter);
    ENTER(status, );
    CHECK(iter, T_ITER, status, );
    iter_obj *it = iter;
    reg_del(it);
    free(it->items); free(it->list); free(it);
}

FANTOM_API void CALLCONV nFANTOM100_iNXTIterator_advance(void *iter, ViStatus *status)
{
    ENTER(status, );
    CHECK(iter, T_ITER, status, );
    iter_obj *it = iter;
    if (it->pos < it->count) it->pos++;
    if (it->pos >= it->count) set_status(status, kStatusNoMoreItemsFound);
}

FANTOM_API void CALLCONV nFANTOM100_iNXTIterator_getName(void *iter, ViChar resourceName[], ViStatus *status)
{
    ENTER(status, );
    CHECK(iter, T_ITER, status, );
    iter_obj *it = iter;
    if (it->pos >= it->count) { set_status(status, kStatusInvalidIteratorDereference); return; }
    copy_out(resourceName, it->items[it->pos], RESOURCE_LEN);
    flog("iNXTIterator_getName -> %s", it->items[it->pos]);
}

/* re-run the device search in place (not used by NXT-G 2.1, exported for parity) */
FANTOM_API void CALLCONV nFANTOM100_iNXTIterator_scan(void *iter, ViStatus *status)
{
    ENTER(status, );
    CHECK(iter, T_ITER, status, );
    iter_obj *it = iter, *fresh = iter_new(0, 1, status);
    if (!fresh) return;
    reg_del(fresh);
    free(it->items); free(it->list);
    it->items = fresh->items; it->list = fresh->list; it->count = fresh->count; it->pos = 0;
    free(fresh);
}

FANTOM_API void *CALLCONV nFANTOM100_createNXT(const ViChar *resource, ViStatus *status, ViBoolean checkFirmwareVersion);

FANTOM_API void *CALLCONV nFANTOM100_iNXTIterator_getNXT(void *iter, ViStatus *status)
{
    ENTER(status, NULL);
    CHECK(iter, T_ITER, status, NULL);
    iter_obj *it = iter;
    if (it->pos >= it->count) { set_status(status, kStatusInvalidIteratorDereference); return NULL; }
    return nFANTOM100_createNXT(it->items[it->pos], status, 1);
}

/* ===================================================================== NXT */
FANTOM_API void CALLCONV nFANTOM100_iNXT_getFirmwareVersion(void *nxt, ViUInt8 *protMajor, ViUInt8 *protMinor,
                                                             ViUInt8 *fwMajor, ViUInt8 *fwMinor, ViStatus *status);

FANTOM_API void *CALLCONV nFANTOM100_createNXT(const ViChar *resource, ViStatus *status, ViBoolean checkFirmwareVersion)
{
    flog("createNXT(%s, checkFW=%u)", resource ? resource : "(null)", checkFirmwareVersion);
    ENTER(status, NULL);
    if (!resource || !*resource) { set_status(status, VI_ERROR_RSRC_NFOUND); return NULL; }
    nxt_obj *n = calloc(1, sizeof *n);
    if (!n) { set_status(status, VI_ERROR_ALLOC); return NULL; }
    int32_t st = 0;
    n->link = link_open(resource, &st);
    if (!n->link) { free(n); set_status(status, st ? st : VI_ERROR_RSRC_NFOUND); return NULL; }
    copy_out(n->resource, resource, RESOURCE_LEN);
    fm_init(&n->lock);
    reg_add(n, T_NXT);
    if (checkFirmwareVersion) {
        ViUInt8 a, b, c, d;
        ViStatus s2 = 0;
        nFANTOM100_iNXT_getFirmwareVersion(n, &a, &b, &c, &d, &s2);
        flog("  firmware %u.%02u protocol %u.%u (status %d)", c, d, a, b, s2);
        if (s2 < 0) set_status(status, s2);
    }
    return n;
}

FANTOM_API void CALLCONV nFANTOM100_destroyNXT(void *nxt, ViStatus *status)
{
    flog("destroyNXT(%p)", nxt);
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    nxt_obj *n = nxt;
    reg_del(n);
    link_close(n->link);
    fm_free(&n->lock);
    free(n);
}

/* Listener objects (WiFi in later Fantom versions): accepted but inert. */
FANTOM_API void *CALLCONV nFANTOM100_createNXTListener(const ViChar *resource, ViStatus *status)
{
    flog("createNXTListener(%s) [inert]", resource ? resource : "(null)");
    ENTER(status, NULL);
    void *p = calloc(1, 1);
    return reg_add(p, T_LISTENER);
}

FANTOM_API void CALLCONV nFANTOM100_destroyNXTListener(void *l, ViStatus *status)
{
    ENTER(status, );
    CHECK(l, T_LISTENER, status, );
    reg_del(l);
    free(l);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_getFirmwareVersion(void *nxt, ViUInt8 *protMajor, ViUInt8 *protMinor,
                                                             ViUInt8 *fwMajor, ViUInt8 *fwMinor, ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    uint8_t cmd[2] = { NXT_SYSTEM_REPLY, NXT_SYS_GET_FIRMWARE }, r[NXT_MAX_PACKET];
    if (nxt_cmd(nxt, cmd, 2, r, sizeof r, DEFAULT_TMO, status) < 7) return;
    if (protMinor) *protMinor = r[3];
    if (protMajor) *protMajor = r[4];
    if (fwMinor) *fwMinor = r[5];
    if (fwMajor) *fwMajor = r[6];
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_sendDirectCommand(void *nxt, ViBoolean requireResponse,
        const ViByte *command, ViUInt32 commandSize, ViByte *response, ViUInt32 responseSize, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(nxt, T_NXT, status, 0);
    if (!command || !commandSize || commandSize + 1 > NXT_MAX_PACKET ||
        (requireResponse && (!response || !responseSize))) {
        set_status(status, VI_ERROR_USER_BUF);
        return 0;
    }
    nxt_obj *n = nxt;
    uint8_t pkt[NXT_MAX_PACKET], r[NXT_MAX_PACKET];
    pkt[0] = requireResponse ? NXT_DIRECT_REPLY : NXT_DIRECT_NOREPLY;
    memcpy(pkt + 1, command, commandSize);
    size_t got = 0;
    fm_lock(&n->lock);
    int32_t e = link_xfer(n->link, pkt, commandSize + 1, requireResponse != 0, r, sizeof r, &got, DEFAULT_TMO);
    fm_unlock(&n->lock);
    flog("sendDirectCommand(op=%#04x, len=%u, reply=%u) -> %d, %zu bytes", command[0], commandSize, requireResponse, e, got);
    if (e) { set_status(status, e); return 0; }
    if (!requireResponse) return 0;
    if (got > 1) {
        size_t n2 = got - 1 < responseSize ? got - 1 : responseSize;
        memcpy(response, r + 1, n2);
    }
    return (ViUInt32)got;
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_getDeviceInfo(void *nxt, ViChar name[], ViByte btAddress[],
        ViUInt8 signalStrength[], ViUInt32 *availableFlash, ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    uint8_t cmd[2] = { NXT_SYSTEM_REPLY, NXT_SYS_GET_DEVICE_INFO }, r[NXT_MAX_PACKET];
    if (nxt_cmd(nxt, cmd, 2, r, sizeof r, DEFAULT_TMO, status) < 33) return;
    if (name) { memcpy(name, r + 3, 15); name[15] = 0; }
    if (btAddress) memcpy(btAddress, r + 18, 6);
    if (signalStrength) memcpy(signalStrength, r + 25, 4);
    if (availableFlash) *availableFlash = get_u32(r + 29);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_setName(void *nxt, const ViChar *newName, ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    uint8_t cmd[18] = { NXT_SYSTEM_REPLY, NXT_SYS_SET_BRICK_NAME }, r[NXT_MAX_PACKET];
    if (newName) strncpy((char *)cmd + 2, newName, 15);
    nxt_cmd(nxt, cmd, sizeof cmd, r, sizeof r, DEFAULT_TMO, status);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_getResourceString(void *nxt, ViChar resource[], ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    copy_out(resource, ((nxt_obj *)nxt)->resource, RESOURCE_LEN);
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_write(void *nxt, const ViByte *buf, ViUInt32 n, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(nxt, T_NXT, status, 0);
    nxt_obj *o = nxt;
    fm_lock(&o->lock);
    int32_t e = link_write(o->link, buf, n);
    fm_unlock(&o->lock);
    if (e) { set_status(status, e); return 0; }
    return n;
}

static ViUInt32 raw_read(void *nxt, ViByte *buf, ViUInt32 n, uint32_t tmo, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(nxt, T_NXT, status, 0);
    nxt_obj *o = nxt;
    size_t got = 0;
    fm_lock(&o->lock);
    int32_t e = link_read(o->link, buf, n, &got, tmo);
    fm_unlock(&o->lock);
    if (e) { set_status(status, e); return 0; }
    return (ViUInt32)got;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_read(void *nxt, ViByte *buf, ViUInt32 n, ViStatus *status)
{
    return raw_read(nxt, buf, n, DEFAULT_TMO, status);
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_readImmediate(void *nxt, ViByte *buf, ViUInt32 n, ViStatus *status)
{
    return raw_read(nxt, buf, n, 50, status);
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_pollAvailableLength(void *nxt, ViUInt32 bufferIndex, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(nxt, T_NXT, status, 0);
    uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_POLL_LENGTH, (uint8_t)bufferIndex }, r[NXT_MAX_PACKET];
    if (nxt_cmd(nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, status) < 5) return 0;
    return r[4];
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iNXT_readBufferData(void *nxt, ViByte *data, ViUInt32 bufferIndex,
                                                             ViUInt32 n, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(nxt, T_NXT, status, 0);
    if (n > 58) n = 58;
    uint8_t cmd[4] = { NXT_SYSTEM_REPLY, NXT_SYS_POLL, (uint8_t)bufferIndex, (uint8_t)n }, r[NXT_MAX_PACKET];
    size_t got = nxt_cmd(nxt, cmd, 4, r, sizeof r, DEFAULT_TMO, status);
    if (got < 5) return 0;
    ViUInt32 len = r[4];
    if (len > got - 5) len = (ViUInt32)(got - 5);
    if (data) memcpy(data, r + 5, len);
    return len;
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_eraseUserFlash(void *nxt, ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    uint8_t cmd[2] = { NXT_SYSTEM_REPLY, NXT_SYS_DELETE_USER_FLASH }, r[NXT_MAX_PACKET];
    nxt_cmd(nxt, cmd, 2, r, sizeof r, 30000, status);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_bluetoothFactoryReset(void *nxt, ViStatus *status)
{
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    if (strncmp(((nxt_obj *)nxt)->resource, "BTH", 3) == 0) { set_status(status, kStatusIllegalOperation); return; }
    uint8_t cmd[2] = { NXT_SYSTEM_REPLY, NXT_SYS_BT_FACTORY_RESET }, r[NXT_MAX_PACKET];
    nxt_cmd(nxt, cmd, 2, r, sizeof r, DEFAULT_TMO, status);
}

/* Firmware updates are left to fwflash (libnxt). Tell the user once per process: on stderr
 * and, under Windows/wine, in a message box (user32 loaded on demand, so the DLL keeps its
 * small import list). */
#define FIRMWARE_PLACEHOLDER "USB0::0x03EB::0x6124::FANTOM-SHIM::RAW"
static int firmware_refused;

static void firmware_hint(void)
{
    static int shown;
    if (shown++) return;
    static const char text[] =
        "Firmware updates are not supported by fantom-shim. Your NXT was not changed.\n\n"
        "On Linux, use fwflash from libnxt instead (package \"libnxt\") while NXT-G is closed. "
        "The firmware file is in NXT-G's engine\\Firmware folder.\n\n"
        "A brick that only clicks is already in firmware download mode. Otherwise fwflash "
        "resets it, or hold the reset button (pin hole under the USB port) for 5 seconds. "
        "Flashing erases all files on the brick.";
    fprintf(stderr, "[fantom] %s\n", text);
#ifdef _WIN32
    HMODULE u = LoadLibraryA("user32.dll");
    typedef int (WINAPI *msgbox_fn)(HWND, LPCSTR, LPCSTR, UINT);
    msgbox_fn mb = u ? (msgbox_fn)(void *)GetProcAddress(u, "MessageBoxA") : NULL;
    if (mb) mb(NULL, text, "fantom-shim: NXT firmware update", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
#endif
    shown = 1;
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_bootIntoFirmwareDownloadMode(const ViChar *resource, ViStatus *status)
{
    flog("bootIntoFirmwareDownloadMode(%s) [refused: firmware update not supported, see fwflash]",
         resource ? resource : "(null)");
    ENTER(status, );
    /* Not rebooting the brick into SAM-BA: without a flasher here it would be left clicking. */
    firmware_refused = 1;
    firmware_hint();
    set_status(status, kStatusFeatureNotImplemented);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_findDeviceInFirmwareDownloadMode(ViChar resource[], ViStatus *status)
{
    ENTER(status, );
    /* After a refused reboot no brick will ever show up in SAM-BA mode, and NXT-G polls this
     * once a second until one does (errors are ignored). Report a placeholder that nobody can
     * open: NXT-G moves on, fails to open it and ends the update with an error. */
    if (firmware_refused) {
        firmware_refused = 0; /* once: a real clicking brick is found again on the next try */
        copy_out(resource, FIRMWARE_PLACEHOLDER, RESOURCE_LEN);
        return;
    }
    char list[2048] = "";
    int32_t r = link_list(2, 0, list, sizeof list);
    if (r) { set_status(status, r); return; }
    char *nl = strchr(list, '\n');
    if (nl) *nl = 0;
    if (!*list) { set_status(status, kStatusNoMoreItemsFound); return; }
    copy_out(resource, list, RESOURCE_LEN);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_downloadFirmware(void *nxt, const ViByte *fw, ViUInt32 size, ViStatus *status)
{
    flog("downloadFirmware(%u bytes) [not supported, see fwflash]", size);
    (void)fw;
    ENTER(status, );
    CHECK(nxt, T_NXT, status, );
    firmware_hint();
    set_status(status, kStatusFeatureNotImplemented);
}

/* ============================================================= Bluetooth */
FANTOM_API ViBoolean CALLCONV nFANTOM100_isPaired(const ViChar *resource, ViStatus *status)
{
    ENTER(status, 0);
    /* fantom.dll: NULL -> VI_ERROR_INV_RSRC_NAME, "USB..." -> always paired, BTH -> OS pairing state.
     * Pairing is BlueZ's job here, so every BTH resource the bridge lists counts as paired. */
    if (!resource) { set_status(status, (int32_t)0xBFFF0012u); return 0; }
    return strncmp(resource, "USB", 3) == 0 || strncmp(resource, "BTH", 3) == 0;
}

FANTOM_API void CALLCONV nFANTOM100_pairBluetooth(const ViChar *resource, const ViChar *passkey,
                                                  ViChar pairedResource[], ViStatus *status)
{
    (void)passkey;
    ENTER(status, );
    copy_out(pairedResource, resource ? resource : "", RESOURCE_LEN);
}

FANTOM_API void CALLCONV nFANTOM100_unpairBluetooth(const ViChar *resource, ViStatus *status)
{
    (void)resource;
    ENTER(status, );
}

/* ================================================================== files */
FANTOM_API void *CALLCONV nFANTOM100_iNXT_createFile(void *nxt, const ViChar *name, ViStatus *status)
{
    flog("createFile(%s)", name ? name : "(null)");
    ENTER(status, NULL);
    CHECK(nxt, T_NXT, status, NULL);
    if (!valid_name(name)) { set_status(status, kStatusInvalidFilename); return NULL; }
    file_obj *f = calloc(1, sizeof *f);
    f->nxt = nxt;
    f->handle = 0xff;
    strncpy(f->name, name, NXT_NAME_LEN - 1);
    return reg_add(f, T_FILE);
}

FANTOM_API void CALLCONV nFANTOM100_iFile_close(void *file, ViStatus *status);

FANTOM_API void CALLCONV nFANTOM100_iNXT_destroyFile(void *nxt, void *file, ViStatus *status)
{
    (void)nxt;
    ENTER(status, );
    CHECK(file, T_FILE, status, );
    file_obj *f = file;
    if (f->handle != 0xff) { ViStatus s = 0; nFANTOM100_iFile_close(f, &s); }
    reg_del(f);
    free(f);
}

FANTOM_API void CALLCONV nFANTOM100_iFile_getName(void *file, ViChar name[], ViStatus *status)
{
    ENTER(status, );
    CHECK(file, T_FILE, status, );
    copy_out(name, ((file_obj *)file)->name, NXT_NAME_LEN);
}

/* FindFirst on the exact name: size of a file that is not open */
static int lookup_size(nxt_obj *n, const char *name, uint32_t *size, ViStatus *status)
{
    uint8_t cmd[2 + NXT_NAME_LEN] = { NXT_SYSTEM_REPLY, NXT_SYS_FIND_FIRST }, r[NXT_MAX_PACKET];
    put_name(cmd + 2, name);
    if (nxt_cmd(n, cmd, sizeof cmd, r, sizeof r, DEFAULT_TMO, status) < 28) return 0;
    *size = get_u32(r + 24);
    uint8_t c[3] = { NXT_SYSTEM_REPLY, NXT_SYS_CLOSE, r[3] };
    ViStatus s = 0;
    nxt_cmd(n, c, 3, r, sizeof r, DEFAULT_TMO, &s);
    return 1;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iFile_getSize(void *file, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(file, T_FILE, status, 0);
    file_obj *f = file;
    if (f->handle != 0xff) return f->size;
    uint32_t sz = 0;
    if (!lookup_size(f->nxt, f->name, &sz, status)) return 0;
    return sz;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iFile_getAvailableSize(void *file, ViStatus *status)
{
    ENTER(status, 0);
    CHECK(file, T_FILE, status, 0);
    file_obj *f = file;
    if (f->handle == 0xff) { set_status(status, kStatusIllegalOperation); return 0; }
    return f->avail;
}

static void file_open(file_obj *f, uint8_t op, int with_size, uint32_t size, ViStatus *status)
{
    if (f->handle != 0xff) { set_status(status, kStatusDuplicateOpen); return; }
    uint8_t cmd[2 + NXT_NAME_LEN + 4] = { NXT_SYSTEM_REPLY, op }, r[NXT_MAX_PACKET];
    put_name(cmd + 2, f->name);
    size_t len = 2 + NXT_NAME_LEN;
    if (with_size) { put_u32(cmd + len, size); len += 4; }
    size_t got = nxt_cmd(f->nxt, cmd, len, r, sizeof r, DEFAULT_TMO, status);
    flog("file_open(%s, op=%#04x, size=%u) -> status %d", f->name, op, size, *status);
    if (got < 4) return;
    f->handle = r[3];
    f->writing = op != NXT_SYS_OPEN_READ;
    if (op == NXT_SYS_OPEN_READ) {
        f->size = got >= 8 ? get_u32(r + 4) : 0;
        if (!f->size) set_status(status, kStatusWarnEmptyFile);
    } else if (op == NXT_SYS_OPEN_APPEND_DATA) {
        f->avail = got >= 8 ? get_u32(r + 4) : 0;
    } else {
        f->size = size;
        f->avail = size;
    }
}

FANTOM_API void CALLCONV nFANTOM100_iFile_openForRead(void *file, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_open(file, NXT_SYS_OPEN_READ, 0, 0, status);
}
FANTOM_API void CALLCONV nFANTOM100_iFile_openForWrite(void *file, ViUInt32 size, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_open(file, NXT_SYS_OPEN_WRITE, 1, size, status);
}
FANTOM_API void CALLCONV nFANTOM100_iFile_openForLinearWrite(void *file, ViUInt32 size, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_open(file, NXT_SYS_OPEN_WRITE_LINEAR, 1, size, status);
}
FANTOM_API void CALLCONV nFANTOM100_iFile_openForDataWrite(void *file, ViUInt32 size, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_open(file, NXT_SYS_OPEN_WRITE_DATA, 1, size, status);
}
FANTOM_API void CALLCONV nFANTOM100_iFile_openForDataAppend(void *file, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_open(file, NXT_SYS_OPEN_APPEND_DATA, 0, 0, status);
}

FANTOM_API void CALLCONV nFANTOM100_iFile_close(void *file, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_obj *f = file;
    if (f->handle == 0xff) { set_status(status, kStatusIllegalOperation); return; }
    uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_CLOSE, f->handle }, r[NXT_MAX_PACKET];
    f->handle = 0xff;
    nxt_cmd(f->nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, status);
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iFile_read(void *file, ViByte *buf, ViUInt32 n, ViStatus *status)
{
    ENTER(status, 0); CHECK(file, T_FILE, status, 0);
    file_obj *f = file;
    if (f->handle == 0xff || f->writing) { set_status(status, kStatusIllegalOperation); return 0; }
    ViUInt32 total = 0;
    while (total < n) {
        uint16_t chunk = (uint16_t)((n - total) > 58 ? 58 : (n - total));
        uint8_t cmd[5] = { NXT_SYSTEM_REPLY, NXT_SYS_READ, f->handle }, r[NXT_MAX_PACKET];
        put_u16(cmd + 3, chunk);
        size_t got = nxt_cmd(f->nxt, cmd, 5, r, sizeof r, DEFAULT_TMO, status);
        if (got < 6) break;
        uint16_t len = get_u16(r + 4);
        if (len > got - 6) len = (uint16_t)(got - 6);
        memcpy(buf + total, r + 6, len);
        total += len;
        if (len < chunk) break;
    }
    return total;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iFile_write(void *file, const ViByte *buf, ViUInt32 n, ViStatus *status)
{
    ENTER(status, 0); CHECK(file, T_FILE, status, 0);
    file_obj *f = file;
    if (f->handle == 0xff || !f->writing) { set_status(status, kStatusIllegalOperation); return 0; }
    ViUInt32 total = 0;
    while (total < n) {
        uint32_t chunk = (n - total) > 61 ? 61 : (n - total);
        uint8_t cmd[NXT_MAX_PACKET] = { NXT_SYSTEM_REPLY, NXT_SYS_WRITE, f->handle }, r[NXT_MAX_PACKET];
        memcpy(cmd + 3, buf + total, chunk);
        size_t got = nxt_cmd(f->nxt, cmd, 3 + chunk, r, sizeof r, DEFAULT_TMO, status);
        if (got < 6) break;
        uint16_t len = get_u16(r + 4);
        total += len;
        if (len < chunk) break;
    }
    return total;
}

FANTOM_API void CALLCONV nFANTOM100_iFile_remove(void *file, ViStatus *status)
{
    ENTER(status, ); CHECK(file, T_FILE, status, );
    file_obj *f = file;
    uint8_t cmd[2 + NXT_NAME_LEN] = { NXT_SYSTEM_REPLY, NXT_SYS_DELETE }, r[NXT_MAX_PACKET];
    put_name(cmd + 2, f->name);
    nxt_cmd(f->nxt, cmd, sizeof cmd, r, sizeof r, DEFAULT_TMO, status);
    flog("remove(%s) -> %d", f->name, *status);
}

/* ========================================================= file iterator */
/* End of a FIND_NEXT / FIND_NEXT_MODULE search. Firmware 1.31 keeps the search handle open
 * after reporting "no more files/modules" (checked on a real NXT 2.0), so close it here or the
 * brick runs out of its 16 handles after a few listings. A failing close is harmless. */
static void close_search_handle(void *nxt, uint8_t opcode, uint8_t handle)
{
    uint8_t cmd[3] = { NXT_SYSTEM_REPLY, opcode, handle }, r[NXT_MAX_PACKET];
    ViStatus s = 0;
    nxt_cmd(nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, &s);
}

FANTOM_API void *CALLCONV nFANTOM100_iNXT_createFileIterator(void *nxt, const ViChar *pattern, ViStatus *status)
{
    flog("createFileIterator(%s)", pattern ? pattern : "(null)");
    ENTER(status, NULL);
    CHECK(nxt, T_NXT, status, NULL);
    if (!valid_name(pattern)) { set_status(status, kStatusInvalidFilename); return NULL; }
    fileiter_obj *it = calloc(1, sizeof *it);
    it->nxt = nxt;
    it->handle = 0xff;
    reg_add(it, T_FILEITER);
    uint8_t cmd[2 + NXT_NAME_LEN] = { NXT_SYSTEM_REPLY, NXT_SYS_FIND_FIRST }, r[NXT_MAX_PACKET];
    put_name(cmd + 2, pattern);
    /* as in fantom.dll: "file not found" keeps its status and leaves an empty iterator */
    if (nxt_cmd(nxt, cmd, sizeof cmd, r, sizeof r, DEFAULT_TMO, status) >= 28) {
        it->handle = r[3];
        memcpy(it->name, r + 4, NXT_NAME_LEN - 1);
        it->size = get_u32(r + 24);
    }
    return it;
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_destroyFileIterator(void *nxt, void *iter, ViStatus *status)
{
    (void)nxt;
    ENTER(status, );
    CHECK(iter, T_FILEITER, status, );
    fileiter_obj *it = iter;
    if (it->handle != 0xff) {
        uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_CLOSE, it->handle }, r[NXT_MAX_PACKET];
        ViStatus s = 0;
        nxt_cmd(it->nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, &s);
    }
    reg_del(it);
    free(it);
}

FANTOM_API void CALLCONV nFANTOM100_iFileIterator_advance(void *iter, ViStatus *status)
{
    ENTER(status, ); CHECK(iter, T_FILEITER, status, );
    fileiter_obj *it = iter;
    if (it->handle == 0xff) { set_status(status, kStatusNoMoreItemsFound); return; }
    uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_FIND_NEXT, it->handle }, r[NXT_MAX_PACKET];
    if (nxt_cmd(it->nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, status) >= 28) {
        it->handle = r[3];
        memset(it->name, 0, sizeof it->name);
        memcpy(it->name, r + 4, NXT_NAME_LEN - 1);
        it->size = get_u32(r + 24);
    } else {
        close_search_handle(it->nxt, NXT_SYS_CLOSE, it->handle);
        it->handle = 0xff;
        it->name[0] = 0;
        it->size = 0;
    }
}

FANTOM_API void CALLCONV nFANTOM100_iFileIterator_getName(void *iter, ViChar name[], ViStatus *status)
{
    ENTER(status, ); CHECK(iter, T_FILEITER, status, );
    fileiter_obj *it = iter;
    if (!it->name[0]) { set_status(status, kStatusInvalidIteratorDereference); return; }
    copy_out(name, it->name, NXT_NAME_LEN);
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iFileIterator_getSize(void *iter, ViStatus *status)
{
    ENTER(status, 0); CHECK(iter, T_FILEITER, status, 0);
    return ((fileiter_obj *)iter)->size;
}

FANTOM_API void *CALLCONV nFANTOM100_iFileIterator_getFile(void *iter, ViStatus *status)
{
    ENTER(status, NULL); CHECK(iter, T_FILEITER, status, NULL);
    fileiter_obj *it = iter;
    if (!it->name[0]) { set_status(status, kStatusInvalidIteratorDereference); return NULL; }
    return nFANTOM100_iNXT_createFile(it->nxt, it->name, status);
}

/* ================================================================ modules */
FANTOM_API void *CALLCONV nFANTOM100_iNXT_createModule(void *nxt, const ViChar *name, ViUInt32 id,
                                                       ViUInt32 size, ViUInt32 iomapSize, ViStatus *status)
{
    ENTER(status, NULL);
    CHECK(nxt, T_NXT, status, NULL);
    module_obj *m = calloc(1, sizeof *m);
    m->nxt = nxt;
    if (name) strncpy(m->name, name, NXT_NAME_LEN - 1);
    m->id = id; m->size = size; m->iomap_size = iomapSize;
    return reg_add(m, T_MODULE);
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_destroyModule(void *nxt, void *module, ViStatus *status)
{
    (void)nxt;
    ENTER(status, ); CHECK(module, T_MODULE, status, );
    reg_del(module);
    free(module);
}

static void parse_module(module_obj *m, const uint8_t *r)
{
    memset(m->name, 0, sizeof m->name);
    memcpy(m->name, r + 4, NXT_NAME_LEN - 1);
    m->id = get_u32(r + 24);
    m->size = get_u32(r + 28);
    m->iomap_size = get_u16(r + 32);
}

FANTOM_API void *CALLCONV nFANTOM100_iNXT_createModuleIterator(void *nxt, const ViChar *pattern, ViStatus *status)
{
    flog("createModuleIterator(%s)", pattern ? pattern : "(null)");
    ENTER(status, NULL);
    CHECK(nxt, T_NXT, status, NULL);
    moditer_obj *it = calloc(1, sizeof *it);
    it->nxt = nxt;
    it->handle = 0xff;
    it->cur.nxt = nxt;
    reg_add(it, T_MODITER);
    uint8_t cmd[2 + NXT_NAME_LEN] = { NXT_SYSTEM_REPLY, NXT_SYS_FIND_FIRST_MODULE }, r[NXT_MAX_PACKET];
    put_name(cmd + 2, pattern ? pattern : "*.*");
    if (nxt_cmd(nxt, cmd, sizeof cmd, r, sizeof r, DEFAULT_TMO, status) >= 34) {
        it->handle = r[3];
        parse_module(&it->cur, r);
    }
    return it;
}

FANTOM_API void CALLCONV nFANTOM100_iNXT_destroyModuleIterator(void *nxt, void *iter, ViStatus *status)
{
    (void)nxt;
    ENTER(status, ); CHECK(iter, T_MODITER, status, );
    moditer_obj *it = iter;
    if (it->handle != 0xff) {
        uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_CLOSE_MODULE, it->handle }, r[NXT_MAX_PACKET];
        ViStatus s = 0;
        nxt_cmd(it->nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, &s);
    }
    reg_del(it);
    free(it);
}

FANTOM_API void CALLCONV nFANTOM100_iModuleIterator_advance(void *iter, ViStatus *status)
{
    ENTER(status, ); CHECK(iter, T_MODITER, status, );
    moditer_obj *it = iter;
    if (it->handle == 0xff) { set_status(status, kStatusNoMoreItemsFound); return; }
    uint8_t cmd[3] = { NXT_SYSTEM_REPLY, NXT_SYS_FIND_NEXT_MODULE, it->handle }, r[NXT_MAX_PACKET];
    if (nxt_cmd(it->nxt, cmd, 3, r, sizeof r, DEFAULT_TMO, status) >= 34) {
        it->handle = r[3];
        parse_module(&it->cur, r);
    } else {
        close_search_handle(it->nxt, NXT_SYS_CLOSE_MODULE, it->handle);
        it->handle = 0xff;
        it->cur.name[0] = 0;
    }
}

FANTOM_API void CALLCONV nFANTOM100_iModuleIterator_getName(void *iter, ViChar name[], ViStatus *status)
{
    ENTER(status, ); CHECK(iter, T_MODITER, status, );
    moditer_obj *it = iter;
    if (!it->cur.name[0]) { set_status(status, kStatusInvalidIteratorDereference); return; }
    copy_out(name, it->cur.name, NXT_NAME_LEN);
}

FANTOM_API void *CALLCONV nFANTOM100_iModuleIterator_getModule(void *iter, ViStatus *status)
{
    ENTER(status, NULL); CHECK(iter, T_MODITER, status, NULL);
    moditer_obj *it = iter;
    if (!it->cur.name[0]) { set_status(status, kStatusInvalidIteratorDereference); return NULL; }
    return nFANTOM100_iNXT_createModule(it->nxt, it->cur.name, it->cur.id, it->cur.size, it->cur.iomap_size, status);
}

FANTOM_API void CALLCONV nFANTOM100_iModule_getName(void *module, ViChar name[], ViStatus *status)
{
    ENTER(status, ); CHECK(module, T_MODULE, status, );
    copy_out(name, ((module_obj *)module)->name, NXT_NAME_LEN);
}
FANTOM_API ViUInt32 CALLCONV nFANTOM100_iModule_getModuleID(void *module, ViStatus *status)
{
    ENTER(status, 0); CHECK(module, T_MODULE, status, 0);
    return ((module_obj *)module)->id;
}
FANTOM_API ViUInt32 CALLCONV nFANTOM100_iModule_getModuleSize(void *module, ViStatus *status)
{
    ENTER(status, 0); CHECK(module, T_MODULE, status, 0);
    return ((module_obj *)module)->size;
}
FANTOM_API ViUInt32 CALLCONV nFANTOM100_iModule_getIOMapSize(void *module, ViStatus *status)
{
    ENTER(status, 0); CHECK(module, T_MODULE, status, 0);
    return ((module_obj *)module)->iomap_size;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iModule_readIOMap(void *module, ViUInt32 offset, ViUInt32 n,
                                                           ViByte *buf, ViStatus *status)
{
    ENTER(status, 0); CHECK(module, T_MODULE, status, 0);
    module_obj *m = module;
    ViUInt32 total = 0;
    while (total < n) {
        uint16_t chunk = (uint16_t)((n - total) > 55 ? 55 : (n - total));
        uint8_t cmd[10] = { NXT_SYSTEM_REPLY, NXT_SYS_READ_IOMAP }, r[NXT_MAX_PACKET];
        put_u32(cmd + 2, m->id);
        put_u16(cmd + 6, (uint16_t)(offset + total));
        put_u16(cmd + 8, chunk);
        size_t got = nxt_cmd(m->nxt, cmd, 10, r, sizeof r, DEFAULT_TMO, status);
        if (got < 9) break;
        uint16_t len = get_u16(r + 7);
        if (len > got - 9) len = (uint16_t)(got - 9);
        memcpy(buf + total, r + 9, len);
        total += len;
        if (len < chunk) break;
    }
    return total;
}

FANTOM_API ViUInt32 CALLCONV nFANTOM100_iModule_writeIOMap(void *module, ViUInt32 offset, ViUInt32 n,
                                                            const ViByte *buf, ViStatus *status)
{
    ENTER(status, 0); CHECK(module, T_MODULE, status, 0);
    module_obj *m = module;
    ViUInt32 total = 0;
    while (total < n) {
        uint16_t chunk = (uint16_t)((n - total) > 54 ? 54 : (n - total));
        uint8_t cmd[NXT_MAX_PACKET] = { NXT_SYSTEM_REPLY, NXT_SYS_WRITE_IOMAP }, r[NXT_MAX_PACKET];
        put_u32(cmd + 2, m->id);
        put_u16(cmd + 6, (uint16_t)(offset + total));
        put_u16(cmd + 8, chunk);
        memcpy(cmd + 10, buf + total, chunk);
        size_t got = nxt_cmd(m->nxt, cmd, 10 + chunk, r, sizeof r, DEFAULT_TMO, status);
        if (got < 9) break;
        total += get_u16(r + 7);
    }
    return total;
}

