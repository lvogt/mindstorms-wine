/* A simulated NXT brick (firmware 1.31 behaviour, in-memory flash) for testing without hardware. */
#include "mock_nxt.h"
#include "nxt_proto.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MOCK_FLASH   (128 * 1024)
#define MOCK_FILES   64
#define MOCK_HANDLES 16

enum { H_FREE, H_READ, H_WRITE, H_FIND, H_MODFIND };

typedef struct { char name[NXT_NAME_LEN]; uint8_t *data; uint32_t size, len; int used; } mfile;
typedef struct { int kind; int file; uint32_t pos; char pattern[NXT_NAME_LEN]; } mhandle;

typedef struct { const char *name; uint32_t id, size; uint16_t iomap; } mmodule;
static const mmodule modules[] = {
    { "Command.mod",  0x00010001, 0, 0x0028 }, { "Output.mod",  0x00020001, 0, 0x0060 },
    { "Input.mod",    0x00030001, 0, 0x00a0 }, { "Button.mod",  0x00040001, 0, 0x0010 },
    { "Comm.mod",     0x00050001, 0, 0x04b0 }, { "IOCtrl.mod",  0x00060001, 0, 0x0004 },
    { "Led.mod",      0x00070001, 0, 0x0004 }, { "Sound.mod",   0x00080001, 0, 0x0018 },
    { "Loader.mod",   0x00090001, 0, 0x0008 }, { "Display.mod", 0x000a0001, 0, 0x04c8 },
    { "Low Speed.mod",0x000b0001, 0, 0x0140 }, { "Ui.mod",      0x000c0001, 0, 0x0020 },
};
#define NMOD (sizeof modules / sizeof modules[0])

struct mock_nxt {
    char name[16];
    uint8_t btaddr[6];
    mfile files[MOCK_FILES];
    mhandle h[MOCK_HANDLES];
    uint8_t iomap[NMOD][0x4c8];
    char running[NXT_NAME_LEN];
    uint8_t pending[NXT_MAX_PACKET];  /* reply kept for raw read() */
    size_t pending_len;
};

mock_nxt *mock_new(const char *name)
{
    mock_nxt *m = calloc(1, sizeof *m);
    strncpy(m->name, name, 15);
    static const uint8_t addr[6] = { 0x00, 0x16, 0x53, 0x00, 0xc0, 0xde };
    memcpy(m->btaddr, addr, 6);
    return m;
}

void mock_free(mock_nxt *m)
{
    for (int i = 0; i < MOCK_FILES; i++) free(m->files[i].data);
    free(m);
}

static uint32_t free_flash(mock_nxt *m)
{
    uint32_t used = 0;
    for (int i = 0; i < MOCK_FILES; i++)
        if (m->files[i].used) used += (m->files[i].size + 255) & ~255u;
    return used >= MOCK_FLASH ? 0 : MOCK_FLASH - used;
}

static int ci_match(const char *pat, const char *s)
{
    /* NXT patterns: "*.*", "*.ext", "name.*", "name.ext" */
    const char *pd = strrchr(pat, '.'), *sd = strrchr(s, '.');
    if (!pd || !sd) return strcasecmp(pat, s) == 0;
    size_t pb = (size_t)(pd - pat), sb = (size_t)(sd - s);
    int base_ok = (pb == 1 && pat[0] == '*') || (pb == sb && strncasecmp(pat, s, pb) == 0);
    int ext_ok = strcmp(pd + 1, "*") == 0 || strcasecmp(pd + 1, sd + 1) == 0;
    return base_ok && ext_ok;
}

static int find_file(mock_nxt *m, const char *name)
{
    for (int i = 0; i < MOCK_FILES; i++)
        if (m->files[i].used && strcasecmp(m->files[i].name, name) == 0) return i;
    return -1;
}

static int new_handle(mock_nxt *m, int kind)
{
    for (int i = 0; i < MOCK_HANDLES; i++)
        if (m->h[i].kind == H_FREE) { memset(&m->h[i], 0, sizeof m->h[i]); m->h[i].kind = kind; return i; }
    return -1;
}

static int file_busy(mock_nxt *m, int f)
{
    for (int i = 0; i < MOCK_HANDLES; i++)
        if ((m->h[i].kind == H_READ || m->h[i].kind == H_WRITE) && m->h[i].file == f) return 1;
    return 0;
}

static void get_name(char *dst, const uint8_t *src)
{
    memcpy(dst, src, NXT_NAME_LEN - 1);
    dst[NXT_NAME_LEN - 1] = 0;
}

/* find the next file matching handle's pattern, starting after index 'from' */
static int find_from(mock_nxt *m, mhandle *h, int from, uint8_t *r)
{
    for (int i = from; i < MOCK_FILES; i++) {
        if (m->files[i].used && ci_match(h->pattern, m->files[i].name)) {
            h->file = i;
            memcpy(r + 4, m->files[i].name, NXT_NAME_LEN);
            put_u32(r + 24, m->files[i].size);
            return 1;
        }
    }
    return 0;
}

static int find_mod_from(mhandle *h, int from, uint8_t *r)
{
    for (int i = from; i < (int)NMOD; i++) {
        if (ci_match(h->pattern, modules[i].name)) {
            h->file = i;
            memset(r + 4, 0, NXT_NAME_LEN);
            memcpy(r + 4, modules[i].name, strlen(modules[i].name));
            put_u32(r + 24, modules[i].id);
            put_u32(r + 28, modules[i].size);
            put_u16(r + 32, modules[i].iomap);
            return 1;
        }
    }
    return 0;
}

static size_t sys_cmd(mock_nxt *m, const uint8_t *c, size_t len, uint8_t *r)
{
    uint8_t op = c[1];
    char name[NXT_NAME_LEN];
    r[0] = NXT_REPLY; r[1] = op; r[2] = 0;
    switch (op) {
    case NXT_SYS_GET_FIRMWARE:
        r[3] = 124; r[4] = 1;   /* protocol 1.124 */
        r[5] = 31;  r[6] = 1;   /* firmware 1.31 */
        return 7;
    case NXT_SYS_GET_DEVICE_INFO:
        memset(r + 3, 0, 30);
        memcpy(r + 3, m->name, strlen(m->name));
        memcpy(r + 18, m->btaddr, 6);
        put_u32(r + 29, free_flash(m));
        return 33;
    case NXT_SYS_SET_BRICK_NAME:
        memset(m->name, 0, sizeof m->name);
        if (len > 2) memcpy(m->name, c + 2, len - 2 > 15 ? 15 : len - 2);
        return 3;
    case NXT_SYS_OPEN_READ: {
        get_name(name, c + 2);
        int f = find_file(m, name);
        if (f < 0) { r[2] = 0x87; return 3; }
        if (file_busy(m, f)) { r[2] = 0x8b; return 3; }
        int h = new_handle(m, H_READ);
        if (h < 0) { r[2] = 0x81; return 3; }
        m->h[h].file = f;
        r[3] = (uint8_t)h;
        put_u32(r + 4, m->files[f].size);
        return 8;
    }
    case NXT_SYS_OPEN_WRITE: case NXT_SYS_OPEN_WRITE_LINEAR: case NXT_SYS_OPEN_WRITE_DATA: {
        if (len < 26) { r[2] = 0x8a; return 3; }
        get_name(name, c + 2);
        uint32_t size = get_u32(c + 22);
        if (find_file(m, name) >= 0) { r[2] = 0x8f; return 3; }
        if (size > free_flash(m)) { r[2] = 0x82; return 3; }
        int f = -1;
        for (int i = 0; i < MOCK_FILES; i++) if (!m->files[i].used) { f = i; break; }
        if (f < 0) { r[2] = 0x83; return 3; }
        int h = new_handle(m, H_WRITE);
        if (h < 0) { r[2] = 0x81; return 3; }
        mfile *mf = &m->files[f];
        memset(mf, 0, sizeof *mf);
        strncpy(mf->name, name, NXT_NAME_LEN - 1);
        mf->used = 1;
        mf->size = size;
        mf->data = calloc(1, size ? size : 1);
        m->h[h].file = f;
        r[3] = (uint8_t)h;
        return 4;
    }
    case NXT_SYS_OPEN_APPEND_DATA: {
        get_name(name, c + 2);
        int f = find_file(m, name);
        if (f < 0) { r[2] = 0x87; return 3; }
        int h = new_handle(m, H_WRITE);
        if (h < 0) { r[2] = 0x81; return 3; }
        m->h[h].file = f;
        m->h[h].pos = m->files[f].len;
        r[3] = (uint8_t)h;
        put_u32(r + 4, m->files[f].size - m->files[f].len);
        return 8;
    }
    case NXT_SYS_READ: {
        uint8_t h = c[2];
        uint16_t n = get_u16(c + 3);
        r[3] = h;
        if (h >= MOCK_HANDLES || m->h[h].kind != H_READ) { r[2] = 0x93; return 4; }
        mfile *mf = &m->files[m->h[h].file];
        uint32_t left = mf->size - m->h[h].pos;
        if (n > 58) n = 58;
        if (n > left) n = (uint16_t)left;
        memcpy(r + 6, mf->data + m->h[h].pos, n);
        m->h[h].pos += n;
        put_u16(r + 4, n);
        if (!n) r[2] = 0x85;
        return 6 + n;
    }
    case NXT_SYS_WRITE: {
        uint8_t h = c[2];
        r[3] = h;
        if (h >= MOCK_HANDLES || m->h[h].kind != H_WRITE) { r[2] = 0x93; return 4; }
        mfile *mf = &m->files[m->h[h].file];
        uint32_t n = (uint32_t)(len - 3), left = mf->size - m->h[h].pos;
        if (n > left) { n = left; r[2] = 0x8e; }
        memcpy(mf->data + m->h[h].pos, c + 3, n);
        m->h[h].pos += n;
        if (m->h[h].pos > mf->len) mf->len = m->h[h].pos;
        put_u16(r + 4, (uint16_t)n);
        return 6;
    }
    case NXT_SYS_CLOSE: case NXT_SYS_CLOSE_MODULE: {
        uint8_t h = c[2];
        r[3] = h;
        if (h >= MOCK_HANDLES || m->h[h].kind == H_FREE) { r[2] = 0x88; return 4; }
        m->h[h].kind = H_FREE;
        return 4;
    }
    case NXT_SYS_DELETE: {
        get_name(name, c + 2);
        memcpy(r + 3, c + 2, NXT_NAME_LEN);
        int f = find_file(m, name);
        if (f < 0) { r[2] = 0x87; return 23; }
        if (file_busy(m, f)) { r[2] = 0x8b; return 23; }
        free(m->files[f].data);
        memset(&m->files[f], 0, sizeof m->files[f]);
        return 23;
    }
    case NXT_SYS_FIND_FIRST: {
        int h = new_handle(m, H_FIND);
        if (h < 0) { r[2] = 0x81; return 3; }
        get_name(m->h[h].pattern, c + 2);
        r[3] = (uint8_t)h;
        memset(r + 4, 0, 24);
        if (!find_from(m, &m->h[h], 0, r)) { m->h[h].kind = H_FREE; r[2] = 0x87; }
        return 28;
    }
    case NXT_SYS_FIND_NEXT: {
        uint8_t h = c[2];
        r[3] = h;
        memset(r + 4, 0, 24);
        if (h >= MOCK_HANDLES || m->h[h].kind != H_FIND) { r[2] = 0x93; return 28; }
        /* like firmware 1.31: the handle stays open at the end, the client must close it */
        if (!find_from(m, &m->h[h], m->h[h].file + 1, r)) r[2] = 0x87;
        return 28;
    }
    case NXT_SYS_FIND_FIRST_MODULE: {
        int h = new_handle(m, H_MODFIND);
        if (h < 0) { r[2] = 0x81; return 3; }
        get_name(m->h[h].pattern, c + 2);
        r[3] = (uint8_t)h;
        memset(r + 4, 0, 30);
        if (!find_mod_from(&m->h[h], 0, r)) { m->h[h].kind = H_FREE; r[2] = 0x90; }
        return 34;
    }
    case NXT_SYS_FIND_NEXT_MODULE: {
        uint8_t h = c[2];
        r[3] = h;
        memset(r + 4, 0, 30);
        if (h >= MOCK_HANDLES || m->h[h].kind != H_MODFIND) { r[2] = 0x93; return 34; }
        if (!find_mod_from(&m->h[h], m->h[h].file + 1, r)) r[2] = 0x90;
        return 34;
    }
    case NXT_SYS_READ_IOMAP: case NXT_SYS_WRITE_IOMAP: {
        uint32_t id = get_u32(c + 2);
        uint16_t off = get_u16(c + 6), n = get_u16(c + 8);
        put_u32(r + 3, id);
        int mi = -1;
        for (int i = 0; i < (int)NMOD; i++) if (modules[i].id == id) mi = i;
        if (mi < 0) { r[2] = 0x90; put_u16(r + 7, 0); return 9; }
        if ((uint32_t)off + n > modules[mi].iomap) { r[2] = 0x91; put_u16(r + 7, 0); return 9; }
        if (op == NXT_SYS_WRITE_IOMAP) {
            if (n > len - 10) n = (uint16_t)(len - 10);
            memcpy(m->iomap[mi] + off, c + 10, n);
            put_u16(r + 7, n);
            return 9;
        }
        if (n > 55) n = 55;
        /* Loader IOMap: free user flash at offset 4 */
        if (modules[mi].id == 0x00090001) put_u32(m->iomap[mi] + 4, free_flash(m));
        memcpy(r + 9, m->iomap[mi] + off, n);
        put_u16(r + 7, n);
        return 9 + n;
    }
    case NXT_SYS_DELETE_USER_FLASH:
        for (int i = 0; i < MOCK_FILES; i++) { free(m->files[i].data); memset(&m->files[i], 0, sizeof m->files[i]); }
        for (int i = 0; i < MOCK_HANDLES; i++) m->h[i].kind = H_FREE;
        return 3;
    case NXT_SYS_POLL_LENGTH:
        r[3] = len > 2 ? c[2] : 0; r[4] = 0;
        return 5;
    case NXT_SYS_POLL:
        r[3] = len > 2 ? c[2] : 0; r[4] = 0;
        return 5;
    case NXT_SYS_BOOT: case NXT_SYS_BT_FACTORY_RESET:
        return 3;
    default:
        r[2] = 0xbe;   /* unknown command opcode */
        return 3;
    }
}

static size_t direct_cmd(mock_nxt *m, const uint8_t *c, size_t len, uint8_t *r)
{
    uint8_t op = c[1];
    r[0] = NXT_REPLY; r[1] = op; r[2] = 0;
    switch (op) {
    case 0x00: {  /* StartProgram */
        char name[NXT_NAME_LEN];
        get_name(name, c + 2);
        if (find_file(m, name) < 0) { r[2] = 0x87; return 3; }
        strncpy(m->running, name, NXT_NAME_LEN - 1);
        return 3;
    }
    case 0x01:    /* StopProgram */
        if (!m->running[0]) r[2] = 0xec;
        m->running[0] = 0;
        return 3;
    case 0x06:    /* GetOutputState */
        memset(r + 3, 0, 22); r[3] = len > 2 ? c[2] : 0; return 25;
    case 0x07:    /* GetInputValues */
        memset(r + 3, 0, 13); r[3] = len > 2 ? c[2] : 0; r[4] = 1; return 16;
    case 0x0b:    /* GetBatteryLevel */
        put_u16(r + 3, 7800); return 5;
    case 0x0d:    /* KeepAlive: sleep time limit */
        put_u32(r + 3, 600000); return 7;
    case 0x0e:    /* LSGetStatus */
        r[3] = 0; return 4;
    case 0x10:    /* LSRead */
        memset(r + 3, 0, 17); return 20;
    case 0x11:    /* GetCurrentProgramName */
        memset(r + 3, 0, 20);
        if (!m->running[0]) { r[2] = 0xec; return 23; }
        memcpy(r + 3, m->running, strlen(m->running));
        return 23;
    case 0x13:    /* MessageRead: no message */
        memset(r + 3, 0, 61); r[2] = 0x40; return 64;
    case 0x02: case 0x03: case 0x04: case 0x05: case 0x08: case 0x09: case 0x0a: case 0x0c: case 0x0f:
        return 3;
    default:
        r[2] = 0xbe;
        return 3;
    }
}

size_t mock_packet(mock_nxt *m, const uint8_t *pkt, size_t len, uint8_t *reply)
{
    if (len < 2) return 0;
    uint8_t type = pkt[0];
    size_t n = (type & 0x7f) == NXT_SYSTEM_REPLY ? sys_cmd(m, pkt, len, reply)
             : (type & 0x7f) == NXT_DIRECT_REPLY ? direct_cmd(m, pkt, len, reply) : 0;
    if (type & 0x80) return 0;   /* no reply requested */
    return n;
}

void mock_set_pending(mock_nxt *m, const uint8_t *r, size_t n)
{
    if (n > sizeof m->pending) n = sizeof m->pending;
    memcpy(m->pending, r, n);
    m->pending_len = n;
}

size_t mock_take_pending(mock_nxt *m, uint8_t *buf, size_t cap)
{
    size_t n = m->pending_len < cap ? m->pending_len : cap;
    memcpy(buf, m->pending, n);
    m->pending_len = 0;
    return n;
}
