/* Transport between the Fantom API layer and an NXT (implemented by bridge_client.c). */
#ifndef NXT_LINK_H
#define NXT_LINK_H

#include <stdint.h>
#include <stddef.h>

typedef struct nxt_link nxt_link;

/* Newline-separated resource strings. kind: 0 = NXT (USB + BT if search_bt), 2 = SAM-BA devices.
 * Returns a status (0 = ok). */
int32_t link_list(int kind, int search_bt, char *out, size_t cap);
nxt_link *link_open(const char *resource, int32_t *status);
void link_close(nxt_link *l);
/* One full transaction: send a packet; if expect_reply, receive one reply packet. */
int32_t link_xfer(nxt_link *l, const uint8_t *pkt, size_t len, int expect_reply,
                  uint8_t *reply, size_t cap, size_t *got, uint32_t timeout_ms);
int32_t link_write(nxt_link *l, const uint8_t *pkt, size_t len);
int32_t link_read(nxt_link *l, uint8_t *buf, size_t cap, size_t *got, uint32_t timeout_ms);

#endif
