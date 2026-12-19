/* nxt_link implementation that talks to nxtbridge over TCP 127.0.0.1 (Winsock or POSIX). */
#include "link.h"
#include "nxt_proto.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
typedef SOCKET sock_t;
#  define BAD_SOCK INVALID_SOCKET
#  define sock_close closesocket
static void net_init(void)
{
    static LONG done;
    if (InterlockedCompareExchange(&done, 1, 0) == 0) {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
    }
}
#else
#  include <sys/socket.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <arpa/inet.h>
#  include <unistd.h>
typedef int sock_t;
#  define BAD_SOCK (-1)
#  define sock_close close
static void net_init(void) {}
#endif

struct nxt_link { sock_t s; };

static int bridge_port(void)
{
    const char *p = getenv("NXTBRIDGE_PORT");
    int v = p ? atoi(p) : 0;
    return v > 0 && v < 65536 ? v : NXTBRIDGE_DEFAULT_PORT;
}

static sock_t try_connect(void)
{
    net_init();
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BAD_SOCK) return BAD_SOCK;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)bridge_port());
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (struct sockaddr *)&a, sizeof a) != 0) { sock_close(s); return BAD_SOCK; }
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
    return s;
}

#ifdef _WIN32
/* Autostart (wine): when nobody listens on the bridge port, launch the native nxtbridge.
 * Wine executes Linux ELF binaries passed to CreateProcess directly.
 *   FANTOM_SHIM_BRIDGE       path of nxtbridge (Windows or Unix path), or "off";
 *                            default: "nxtbridge" next to fantom.dll (install.sh puts it there)
 *   FANTOM_SHIM_BRIDGE_ARGS  extra arguments, e.g. "--mock -v"
 * The bridge is started with --idle-exit, so it quits after NXT-G is gone. */
#define AUTOSTART_IDLE_EXIT 120
#define AUTOSTART_WAIT_MS   3000

static int bridge_path(wchar_t *out, size_t cap)
{
    const char *env = getenv("FANTOM_SHIM_BRIDGE");
    if (env && *env) {
        if (!_stricmp(env, "off") || !strcmp(env, "0")) return -1;
        if (env[0] == '/') {   /* Unix path -> DOS path via wine's kernel32 helper */
            typedef WCHAR *(CDECL *dosname_fn)(const char *);
            dosname_fn f = (dosname_fn)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "wine_get_dos_file_name");
            WCHAR *w = f ? f(env) : NULL;
            if (!w) return -1;
            lstrcpynW(out, w, (int)cap);
            HeapFree(GetProcessHeap(), 0, w);
            return 0;
        }
        return MultiByteToWideChar(CP_ACP, 0, env, -1, out, (int)cap) ? 0 : -1;
    }
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)bridge_path, &self)) return -1;
    DWORD n = GetModuleFileNameW(self, out, (DWORD)cap);
    if (!n || n >= cap) return -1;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash || (size_t)(slash - out) + 11 >= cap) return -1;
    wcscpy(slash + 1, L"nxtbridge");
    return GetFileAttributesW(out) == INVALID_FILE_ATTRIBUTES ? -1 : 0;
}

static int start_bridge(void)
{
    wchar_t path[MAX_PATH], cmd[MAX_PATH + 512];
    if (bridge_path(path, MAX_PATH)) return -1;
    const char *extra = getenv("FANTOM_SHIM_BRIDGE_ARGS");
    _snwprintf(cmd, sizeof cmd / sizeof *cmd, L"\"%ls\" -p %d --idle-exit %d %hs",
               path, bridge_port(), AUTOSTART_IDLE_EXIT, extra ? extra : "");
    cmd[sizeof cmd / sizeof *cmd - 1] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "[fantom] could not start %ls (error %lu)\n", path, GetLastError());
        return -1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    fprintf(stderr, "[fantom] started %ls\n", cmd);
    return 0;
}

static SRWLOCK autostart_lock = SRWLOCK_INIT;

static sock_t bridge_connect(void)
{
    sock_t s = try_connect();
    if (s != BAD_SOCK) return s;
    /* one thread starts the bridge, the others wait for it and retry */
    AcquireSRWLockExclusive(&autostart_lock);
    static DWORD last_try;
    s = try_connect();
    if (s == BAD_SOCK && (!last_try || GetTickCount() - last_try > AUTOSTART_WAIT_MS)) {
        last_try = GetTickCount();
        if (last_try == 0) last_try = 1;
        if (start_bridge() == 0)
            for (DWORD t0 = GetTickCount(); s == BAD_SOCK && GetTickCount() - t0 < AUTOSTART_WAIT_MS; ) {
                Sleep(50);
                s = try_connect();
            }
    }
    ReleaseSRWLockExclusive(&autostart_lock);
    return s;
}
#else
/* native library: no autostart (tests and native tools run their own bridge) */
static sock_t bridge_connect(void) { return try_connect(); }
#endif

static int send_all(sock_t s, const uint8_t *p, size_t n)
{
    while (n) {
        int r = send(s, (const char *)p, (int)n, 0);
        if (r <= 0) return -1;
        p += r; n -= (size_t)r;
    }
    return 0;
}

static int recv_all(sock_t s, uint8_t *p, size_t n)
{
    while (n) {
        int r = recv(s, (char *)p, (int)n, 0);
        if (r <= 0) return -1;
        p += r; n -= (size_t)r;
    }
    return 0;
}

/* One request/response round trip. Returns status; reply payload copied (truncated) to out. */
static int32_t rpc(sock_t s, uint8_t op, const uint8_t *payload, size_t len, uint8_t *out, size_t cap, size_t *got)
{
    uint8_t hdr[5] = { op };
    put_u32(hdr + 1, (uint32_t)len);
    if (send_all(s, hdr, 5) || (len && send_all(s, payload, len))) return VI_ERROR_IO;
    uint8_t rh[8];
    if (recv_all(s, rh, 8)) return VI_ERROR_IO;
    int32_t st = (int32_t)get_u32(rh);
    uint32_t n = get_u32(rh + 4);
    if (n > BRIDGE_MAX_PAYLOAD) return VI_ERROR_IO;
    uint8_t buf[BRIDGE_MAX_PAYLOAD];
    if (n && recv_all(s, buf, n)) return VI_ERROR_IO;
    size_t c = n < cap ? n : cap;
    if (out && c) memcpy(out, buf, c);
    if (got) *got = c;
    return st;
}

int32_t link_list(int kind, int search_bt, char *out, size_t cap)
{
    sock_t s = bridge_connect();
    if (s == BAD_SOCK) {
        static int warned;
        if (!warned++) fprintf(stderr, "[fantom] nxtbridge not reachable on 127.0.0.1:%d and could not be started"
                                   " - run nxtbridge or set FANTOM_SHIM_BRIDGE\n", bridge_port());
        if (cap) out[0] = 0;
        return kStatusSystemLibraryNotFound;
    }
    uint8_t p[2] = { (uint8_t)search_bt, (uint8_t)kind };
    size_t got = 0;
    int32_t st = rpc(s, BRIDGE_LIST, p, 2, (uint8_t *)out, cap ? cap - 1 : 0, &got);
    if (cap) out[got] = 0;
    sock_close(s);
    return st;
}

nxt_link *link_open(const char *resource, int32_t *status)
{
    sock_t s = bridge_connect();
    if (s == BAD_SOCK) { *status = kStatusSystemLibraryNotFound; return NULL; }
    int32_t st = rpc(s, BRIDGE_OPEN, (const uint8_t *)resource, strlen(resource), NULL, 0, NULL);
    if (st) { *status = st; sock_close(s); return NULL; }
    nxt_link *l = calloc(1, sizeof *l);
    l->s = s;
    return l;
}

void link_close(nxt_link *l)
{
    if (!l) return;
    sock_close(l->s);
    free(l);
}

int32_t link_xfer(nxt_link *l, const uint8_t *pkt, size_t len, int expect_reply,
                  uint8_t *reply, size_t cap, size_t *got, uint32_t timeout_ms)
{
    uint8_t buf[5 + NXT_MAX_PACKET];
    if (len > NXT_MAX_PACKET) return VI_ERROR_USER_BUF;
    put_u32(buf, timeout_ms);
    buf[4] = (uint8_t)(expect_reply != 0);
    memcpy(buf + 5, pkt, len);
    *got = 0;
    return rpc(l->s, BRIDGE_XFER, buf, 5 + len, reply, cap, got);
}

int32_t link_write(nxt_link *l, const uint8_t *pkt, size_t len)
{
    if (len > BRIDGE_MAX_PAYLOAD) return VI_ERROR_USER_BUF;
    return rpc(l->s, BRIDGE_WRITE, pkt, len, NULL, 0, NULL);
}

int32_t link_read(nxt_link *l, uint8_t *buf, size_t cap, size_t *got, uint32_t timeout_ms)
{
    uint8_t p[8];
    put_u32(p, (uint32_t)cap);
    put_u32(p + 4, timeout_ms);
    *got = 0;
    return rpc(l->s, BRIDGE_READ, p, 8, buf, cap, got);
}
