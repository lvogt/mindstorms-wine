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

static sock_t bridge_connect(void)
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
        if (!warned++) fprintf(stderr, "[fantom] nxtbridge not reachable on 127.0.0.1:%d - start nxtbridge\n", bridge_port());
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
