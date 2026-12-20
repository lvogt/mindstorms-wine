/* End-to-end test of the Fantom API against nxtbridge --mock (or a real NXT with -r). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

typedef int32_t ViStatus;
typedef uint16_t ViBoolean;
typedef uint32_t ViUInt32;

void *nFANTOM100_createNXTIterator(ViBoolean bt, ViUInt32 tmo, ViStatus *st);
void nFANTOM100_destroyNXTIterator(void *it, ViStatus *st);
void nFANTOM100_iNXTIterator_getName(void *it, char *res, ViStatus *st);
void nFANTOM100_iNXTIterator_advance(void *it, ViStatus *st);
void *nFANTOM100_iNXTIterator_getNXT(void *it, ViStatus *st);
void *nFANTOM100_createNXT(const char *res, ViStatus *st, ViBoolean check);
void nFANTOM100_destroyNXT(void *n, ViStatus *st);
void nFANTOM100_iNXT_getFirmwareVersion(void *n, uint8_t *a, uint8_t *b, uint8_t *c, uint8_t *d, ViStatus *st);
void nFANTOM100_iNXT_getDeviceInfo(void *n, char *name, uint8_t *bt, uint8_t *sig, ViUInt32 *flash, ViStatus *st);
void nFANTOM100_iNXT_setName(void *n, const char *name, ViStatus *st);
ViUInt32 nFANTOM100_iNXT_sendDirectCommand(void *n, ViBoolean resp, const uint8_t *c, ViUInt32 cn, uint8_t *r, ViUInt32 rn, ViStatus *st);
void *nFANTOM100_iNXT_createFile(void *n, const char *name, ViStatus *st);
void nFANTOM100_iNXT_destroyFile(void *n, void *f, ViStatus *st);
void nFANTOM100_iFile_openForWrite(void *f, ViUInt32 size, ViStatus *st);
void nFANTOM100_iFile_openForRead(void *f, ViStatus *st);
ViUInt32 nFANTOM100_iFile_write(void *f, const uint8_t *b, ViUInt32 n, ViStatus *st);
ViUInt32 nFANTOM100_iFile_read(void *f, uint8_t *b, ViUInt32 n, ViStatus *st);
void nFANTOM100_iFile_close(void *f, ViStatus *st);
void nFANTOM100_iFile_remove(void *f, ViStatus *st);
ViUInt32 nFANTOM100_iFile_getSize(void *f, ViStatus *st);
void *nFANTOM100_iNXT_createFileIterator(void *n, const char *pat, ViStatus *st);
void nFANTOM100_iNXT_destroyFileIterator(void *n, void *it, ViStatus *st);
void nFANTOM100_iFileIterator_getName(void *it, char *name, ViStatus *st);
ViUInt32 nFANTOM100_iFileIterator_getSize(void *it, ViStatus *st);
void nFANTOM100_iFileIterator_advance(void *it, ViStatus *st);
void *nFANTOM100_iNXT_createModuleIterator(void *n, const char *pat, ViStatus *st);
void nFANTOM100_iNXT_destroyModuleIterator(void *n, void *it, ViStatus *st);
void nFANTOM100_iModuleIterator_getName(void *it, char *name, ViStatus *st);
void nFANTOM100_iModuleIterator_advance(void *it, ViStatus *st);
void *nFANTOM100_iModuleIterator_getModule(void *it, ViStatus *st);
void nFANTOM100_iNXT_destroyModule(void *n, void *m, ViStatus *st);
ViUInt32 nFANTOM100_iModule_getModuleID(void *m, ViStatus *st);
ViUInt32 nFANTOM100_iModule_readIOMap(void *m, ViUInt32 off, ViUInt32 n, uint8_t *b, ViStatus *st);
void nFANTOM100_iNXT_bootIntoFirmwareDownloadMode(const char *res, ViStatus *st);
void nFANTOM100_iNXT_findDeviceInFirmwareDownloadMode(char *res, ViStatus *st);

static int fails;
#define EXPECT(cond, ...) do { if (cond) printf("  ok   " __VA_ARGS__); else { printf("  FAIL " __VA_ARGS__); fails++; } printf("\n"); } while (0)

int main(int argc, char **argv)
{
    int real = argc > 1 && !strcmp(argv[1], "-r");
    ViStatus st = 0;
    char res[256] = "";

    printf("iterator\n");
    void *it = nFANTOM100_createNXTIterator(0, 0, &st);
    EXPECT(it && st == 0, "createNXTIterator status=%d", st);
    nFANTOM100_iNXTIterator_getName(it, res, &st);
    EXPECT(st == 0 && strncmp(res, "USB", 3) == 0, "first resource: %s", res);
    void *nxt = nFANTOM100_iNXTIterator_getNXT(it, &st);
    EXPECT(nxt && st == 0, "getNXT status=%d", st);
    nFANTOM100_destroyNXTIterator(it, &st);

    printf("error-in passthrough\n");
    ViStatus bad = -1;
    void *x = nFANTOM100_createNXT(res, &bad, 0);
    EXPECT(!x && bad == -1, "call skipped when status already negative");
    ViStatus s2 = 0;
    nFANTOM100_destroyNXT((void *)0x1234, &s2);
    EXPECT(s2 == (int32_t)0xBFFF000E, "invalid handle -> VI_ERROR_INV_OBJECT (%#x)", (unsigned)s2);

    printf("device\n");
    uint8_t pa, pb, fa, fb;
    nFANTOM100_iNXT_getFirmwareVersion(nxt, &pa, &pb, &fa, &fb, &st);
    EXPECT(st == 0 && fa == 1, "firmware %u.%02u protocol %u.%u", fa, fb, pa, pb);
    char name[16]; uint8_t bt[6], sig[4]; ViUInt32 flash = 0;
    nFANTOM100_iNXT_getDeviceInfo(nxt, name, bt, sig, &flash, &st);
    EXPECT(st == 0, "device '%s' %02X:%02X:%02X:%02X:%02X:%02X free=%u", name, bt[0], bt[1], bt[2], bt[3], bt[4], bt[5], flash);

    printf("direct command (GetBatteryLevel)\n");
    uint8_t cmd[1] = { 0x0B }, rsp[4] = { 0 };
    ViUInt32 n = nFANTOM100_iNXT_sendDirectCommand(nxt, 1, cmd, 1, rsp, sizeof rsp, &st);
    EXPECT(st == 0 && rsp[0] == 0x0B && rsp[1] == 0, "reply opcode=%#04x status=%u battery=%u mV (%u bytes)",
           rsp[0], rsp[1], rsp[2] | rsp[3] << 8, n);

    const char *fname = "shimtest.txt";
    uint8_t data[300];
    for (int i = 0; i < 300; i++) data[i] = (uint8_t)(i * 7);

    printf("file write/read\n");
    void *f = nFANTOM100_iNXT_createFile(nxt, fname, &st);
    nFANTOM100_iFile_openForWrite(f, sizeof data, &st);
    ViUInt32 w = nFANTOM100_iFile_write(f, data, sizeof data, &st);
    nFANTOM100_iFile_close(f, &st);
    EXPECT(st == 0 && w == sizeof data, "wrote %u bytes (status %d)", w, st);
    EXPECT(nFANTOM100_iFile_getSize(f, &st) == sizeof data && st == 0, "getSize on closed file");
    uint8_t back[300] = { 0 };
    nFANTOM100_iFile_openForRead(f, &st);
    ViUInt32 r = nFANTOM100_iFile_read(f, back, sizeof back, &st);
    nFANTOM100_iFile_close(f, &st);
    EXPECT(st == 0 && r == sizeof back && !memcmp(back, data, sizeof data), "read back %u bytes identical", r);
    ViStatus dup = 0;
    nFANTOM100_iFile_openForWrite(f, 10, &dup);
    EXPECT(dup == -142193, "re-create existing file -> FW FileExists (%d)", dup);
    nFANTOM100_iNXT_destroyFile(nxt, f, &st);

    printf("file iterator\n");
    void *fi = nFANTOM100_iNXT_createFileIterator(nxt, "*.*", &st);
    int count = 0, seen = 0;
    while (st == 0) {
        char fn[20];
        nFANTOM100_iFileIterator_getName(fi, fn, &st);
        if (st) break;
        if (!strcmp(fn, fname)) seen = 1;
        count++;
        nFANTOM100_iFileIterator_advance(fi, &st);
    }
    EXPECT(seen, "%d file(s) listed, test file present (end status %d)", count, st);
    st = 0;
    nFANTOM100_iNXT_destroyFileIterator(nxt, fi, &st);

    printf("modules / IOMap\n");
    void *mi = nFANTOM100_iNXT_createModuleIterator(nxt, "*.*", &st);
    int mods = 0;
    void *loader = NULL;
    while (st == 0) {
        char mn[20];
        nFANTOM100_iModuleIterator_getName(mi, mn, &st);
        if (st) break;
        if (!strcmp(mn, "Loader.mod")) loader = nFANTOM100_iModuleIterator_getModule(mi, &st);
        mods++;
        nFANTOM100_iModuleIterator_advance(mi, &st);
    }
    st = 0;
    nFANTOM100_iNXT_destroyModuleIterator(nxt, mi, &st);
    EXPECT(mods >= 10 && loader, "%d modules, Loader.mod id=%#x", mods, loader ? nFANTOM100_iModule_getModuleID(loader, &st) : 0);
    if (loader) {
        uint8_t io[8] = { 0 };
        ViUInt32 k = nFANTOM100_iModule_readIOMap(loader, 0, 8, io, &st);
        EXPECT(st == 0 && k == 8, "Loader IOMap free flash = %u", io[4] | io[5] << 8 | io[6] << 16 | (uint32_t)io[7] << 24);
        nFANTOM100_iNXT_destroyModule(nxt, loader, &st);
    }

    printf("search handles are released (firmware keeps them open at the end, 16 in total)\n");
    int ok_rounds = 0;
    for (int round = 0; round < 20; round++) {
        int n = 0;
        st = 0;
        void *it = nFANTOM100_iNXT_createFileIterator(nxt, "*.*", &st);
        while (st == 0) {
            char fn[20];
            nFANTOM100_iFileIterator_getName(it, fn, &st);
            if (st) break;
            n++;
            nFANTOM100_iFileIterator_advance(it, &st);
        }
        st = 0;
        nFANTOM100_iNXT_destroyFileIterator(nxt, it, &st);
        int m = 0;
        it = nFANTOM100_iNXT_createModuleIterator(nxt, "*.*", &st);
        while (st == 0) {
            char mn[20];
            nFANTOM100_iModuleIterator_getName(it, mn, &st);
            if (st) break;
            m++;
            nFANTOM100_iModuleIterator_advance(it, &st);
        }
        st = 0;
        nFANTOM100_iNXT_destroyModuleIterator(nxt, it, &st);
        if (n == count && m == mods) ok_rounds++;
    }
    EXPECT(ok_rounds == 20, "20 full file + module listings in a row: %d complete", ok_rounds);

    printf("cleanup\n");
    f = nFANTOM100_iNXT_createFile(nxt, fname, &st);
    nFANTOM100_iFile_remove(f, &st);
    EXPECT(st == 0, "removed test file");
    nFANTOM100_iFile_getSize(f, &st);
    EXPECT(st == -142201, "size of removed file -> FW FileNotFound (%d)", st);
    st = 0;
    nFANTOM100_iNXT_destroyFile(nxt, f, &st);
    if (!real) {
        nFANTOM100_iNXT_setName(nxt, "Renamed", &st);
        nFANTOM100_iNXT_getDeviceInfo(nxt, name, bt, sig, &flash, &st);
        EXPECT(st == 0 && !strcmp(name, "Renamed"), "setName -> '%s'", name);
        nFANTOM100_iNXT_setName(nxt, "MockNXT", &st);
    }
    printf("firmware update is refused without leaving NXT-G waiting for a SAM-BA brick\n");
    char fwres[256] = "";
    ViStatus fst = 0;
    nFANTOM100_iNXT_bootIntoFirmwareDownloadMode(res, &fst);
    EXPECT(fst == -142099, "bootIntoFirmwareDownloadMode refused (%d)", fst);
    fst = 0;
    st = 0;
    nFANTOM100_iNXT_getDeviceInfo(nxt, name, bt, sig, &flash, &st);
    EXPECT(st == 0, "brick was not rebooted (still answers)");
    nFANTOM100_iNXT_findDeviceInFirmwareDownloadMode(fwres, &fst);
    EXPECT(fst == 0 && strstr(fwres, "0x03EB"), "findDevice then reports a placeholder: %s", fwres);
    fst = 0;
    void *fwnxt = nFANTOM100_createNXT(fwres, &fst, 0);
    EXPECT(!fwnxt && fst < 0, "placeholder cannot be opened (%d)", fst);
    fst = 0;
    fwres[0] = 0;
    nFANTOM100_iNXT_findDeviceInFirmwareDownloadMode(fwres, &fst);
    EXPECT(fst < 0 && !fwres[0], "placeholder reported only once (then %d)", fst);

    nFANTOM100_destroyNXT(nxt, &st);
    printf(fails ? "\n%d FAILURE(S)\n" : "\nall tests passed\n", fails);
    return fails != 0;
}
