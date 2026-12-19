#ifndef MOCK_NXT_H
#define MOCK_NXT_H
#include <stdint.h>
#include <stddef.h>

typedef struct mock_nxt mock_nxt;
mock_nxt *mock_new(const char *name);
void mock_free(mock_nxt *m);
/* Process one NXT packet; returns reply length (0 if no reply requested). */
size_t mock_packet(mock_nxt *m, const uint8_t *pkt, size_t len, uint8_t *reply);
/* Raw write()/read() support: remember a reply until it is read. */
void mock_set_pending(mock_nxt *m, const uint8_t *r, size_t n);
size_t mock_take_pending(mock_nxt *m, uint8_t *buf, size_t cap);
#endif
