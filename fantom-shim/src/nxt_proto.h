/*
 * NXT protocol constants and Fantom status codes.
 *
 * Status codes were taken from LEGO's fantom.dll 1.2 (2011) by disassembly:
 * Fantom codes are kStatusOffset - n with kStatusOffset = -142000; positive values are warnings.
 */
#ifndef NXT_PROTO_H
#define NXT_PROTO_H

#include <stdint.h>
#include <stddef.h>

/* --- Fantom status codes (ViStatus) ------------------------------------ */
#define kStatusNoError                    0
#define kStatusOffset                     (-142000)
#define kStatusPairingFailed              (kStatusOffset - 5)
#define kStatusBluetoothSearchFailed      (kStatusOffset - 6)
#define kStatusSystemLibraryNotFound      (kStatusOffset - 7)
#define kStatusUnpairingFailed            (kStatusOffset - 8)
#define kStatusInvalidFilename            (kStatusOffset - 9)
#define kStatusInvalidIteratorDereference (kStatusOffset - 10)
#define kStatusLockOperationFailed        (kStatusOffset - 11)
#define kStatusSizeUnknown                (kStatusOffset - 12)
#define kStatusDuplicateOpen              (kStatusOffset - 13)
#define kStatusEmptyFile                  (kStatusOffset - 14)
#define kStatusFirmwareDownloadFailed     (kStatusOffset - 15)
#define kStatusPortNotFound               (kStatusOffset - 16)
#define kStatusNoMoreItemsFound           (kStatusOffset - 17)
#define kStatusTooManyUnconfiguredDevices (kStatusOffset - 18)
#define kStatusCommandMismatch            (kStatusOffset - 19)
#define kStatusIllegalOperation           (kStatusOffset - 20)
#define kStatusBluetoothCacheUpdateFailed (kStatusOffset - 21)
#define kStatusNonNXTDeviceSelected       (kStatusOffset - 22)
#define kStatusRetryConnection            (kStatusOffset - 23)
#define kStatusPowerCycleNXT              (kStatusOffset - 24)
#define kStatusFeatureNotImplemented      (kStatusOffset - 99)
/* firmware error byte 0x81..0x93 -> kStatusOffset - 189 .. - 207 (0x93 -> -142189) */
#define kStatusFWUnknownErrorCode         (kStatusOffset - 208)
#define kStatusFWFileNotFound             (-142336 + 0x87)
#define kStatusFWNoMoreFiles              (-142336 + 0x83)
/* warning (positive) emitted by tFile::openForRead for a zero-length file */
#define kStatusWarnEmptyFile              (-(kStatusEmptyFile))

/* VISA codes fantom.dll reports directly */
#define VI_ERROR_INV_OBJECT     ((int32_t)0xBFFF000Eu)  /* unknown handle */
#define VI_ERROR_RSRC_NFOUND    ((int32_t)0xBFFF0011u)
#define VI_ERROR_ALLOC          ((int32_t)0xBFFF003Cu)
#define VI_ERROR_TMO            ((int32_t)0xBFFF0015u)
#define VI_ERROR_IO             ((int32_t)0xBFFF003Eu)
#define VI_ERROR_INV_PARAMETER  ((int32_t)0xBFFF0078u)
#define VI_ERROR_USER_BUF       ((int32_t)0xBFFF0071u)

/* Map an NXT reply status byte to a Fantom status (exactly as fantom.dll 1.2 does). */
static inline int32_t nxt_fw_status(uint8_t b)
{
    if (b == 0) return kStatusNoError;
    if (b >= 0x81 && b <= 0x93) return -142336 + b;
    return kStatusFWUnknownErrorCode;
}

/* --- NXT packets -------------------------------------------------------- */
#define NXT_DIRECT_REPLY      0x00
#define NXT_SYSTEM_REPLY      0x01
#define NXT_REPLY             0x02
#define NXT_DIRECT_NOREPLY    0x80
#define NXT_SYSTEM_NOREPLY    0x81

#define NXT_MAX_PACKET        64      /* USB bulk packet / max command size */
#define NXT_NAME_LEN          20      /* 15.3 filename + NUL, padded */

/* system commands */
#define NXT_SYS_OPEN_READ          0x80
#define NXT_SYS_OPEN_WRITE         0x81
#define NXT_SYS_READ               0x82
#define NXT_SYS_WRITE              0x83
#define NXT_SYS_CLOSE              0x84
#define NXT_SYS_DELETE             0x85
#define NXT_SYS_FIND_FIRST         0x86
#define NXT_SYS_FIND_NEXT          0x87
#define NXT_SYS_GET_FIRMWARE       0x88
#define NXT_SYS_OPEN_WRITE_LINEAR  0x89
#define NXT_SYS_OPEN_READ_LINEAR   0x8A
#define NXT_SYS_OPEN_WRITE_DATA    0x8B
#define NXT_SYS_OPEN_APPEND_DATA   0x8C
#define NXT_SYS_FIND_FIRST_MODULE  0x90
#define NXT_SYS_FIND_NEXT_MODULE   0x91
#define NXT_SYS_CLOSE_MODULE       0x92
#define NXT_SYS_READ_IOMAP         0x94
#define NXT_SYS_WRITE_IOMAP        0x95
#define NXT_SYS_BOOT               0x97
#define NXT_SYS_SET_BRICK_NAME     0x98
#define NXT_SYS_GET_DEVICE_INFO    0x9B
#define NXT_SYS_DELETE_USER_FLASH  0xA0
#define NXT_SYS_POLL_LENGTH        0xA1
#define NXT_SYS_POLL               0xA2
#define NXT_SYS_BT_FACTORY_RESET   0xA4

/* little-endian helpers (NXT is little-endian on the wire) */
static inline void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void put_u32(uint8_t *p, uint32_t v) { put_u16(p, (uint16_t)v); put_u16(p + 2, (uint16_t)(v >> 16)); }
static inline uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t get_u32(const uint8_t *p) { return get_u16(p) | ((uint32_t)get_u16(p + 2) << 16); }

/* --- bridge wire protocol (DLL <-> nxtbridge, TCP 127.0.0.1) -------------
 * request : u8 op, u32 len (LE), payload
 * response: i32 status (LE), u32 len (LE), payload
 * A connection that did BRIDGE_OPEN is bound to that device until closed.   */
#define NXTBRIDGE_DEFAULT_PORT 47910
#define BRIDGE_LIST   1   /* payload: u8 search_bt, u8 kind (0 NXT, 2 SAM-BA) -> "res\n" list */
#define BRIDGE_OPEN   2   /* payload: resource string          -> empty                  */
#define BRIDGE_WRITE  3   /* payload: one NXT packet           -> empty                  */
#define BRIDGE_READ   4   /* payload: u32 maxlen, u32 tmo_ms   -> one NXT packet         */
#define BRIDGE_HELLO  5   /* payload: none                     -> version string         */
#define BRIDGE_XFER   6   /* payload: u32 tmo_ms, u8 expect_reply, packet -> reply packet
                             (atomic per device, so several handles may share one NXT)   */
#define BRIDGE_MAX_PAYLOAD 4096

#endif
