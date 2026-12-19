/* Bluetooth helpers for nxtbridge: paired-NXT discovery via BlueZ (D-Bus) and RFCOMM sockets. */
#ifndef BLUEZ_H
#define BLUEZ_H

typedef struct {
    char addr[18];      /* "00:16:53:0A:0B:0C" */
    char name[64];
} bt_nxt;

/* Paired NXT bricks known to BlueZ: LEGO address prefix 00:16:53 or class "toy/robot".
 * Returns the number found (<= max), or -1 if BlueZ / the system bus is unavailable.
 * *scanned (optional) receives the number of Bluetooth devices BlueZ knows. */
int bluez_paired_nxts(bt_nxt *out, int max, int *scanned);

/* Connect an RFCOMM socket to addr/channel. Returns a blocking fd, or -1 (errno set). */
int rfcomm_connect(const char *addr, int channel, int timeout_ms);

#endif
