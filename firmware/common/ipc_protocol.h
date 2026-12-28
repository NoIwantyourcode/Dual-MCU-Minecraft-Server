#pragma once
/*
 * Shared framing protocols for Dual-MCU-Minecraft-Server (bareiron, MC 1.21.8 / proto 772)
 *   1. IPC protocol: MCU A (U1) <-> MCU B (U4) over 16-bit parallel bus
 *   2. SPI bridge:   MCU A (U1) <-> ESP32-C6 (U7) TCP:25565 multiplexer
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 1. Inter-MCU Parallel Bus Protocol (U1 <-> U4)
 * ========================================================================== */
#define IPC_MAGIC            0xB18C /* bareiron-1.21.8 dual-MCU tag */
#define IPC_MAX_PAYLOAD      4128U  /* Fits flag byte + bareiron chunk_section[4096] */

typedef enum {
    IPC_CMD_PING          = 0x01,
    IPC_CMD_PONG          = 0x02,
    IPC_CMD_GEN_CHUNK     = 0x10, /* req: ipc_chunk_req_t -> rsp: ipc_chunk_rsp_hdr_t + data */
    IPC_CMD_CHUNK_DATA    = 0x11,
    IPC_CMD_BUILD_SECTION = 0x12, /* req: cx,cy,cz,seed -> rsp: flag byte + chunk_section[4096] */
    IPC_CMD_SECTION_DATA  = 0x13,
    IPC_CMD_SET_BLOCK     = 0x20, /* req: ipc_block_set_t -> rsp: ACK */
    IPC_CMD_GET_BLOCK     = 0x21, /* req: ipc_block_get_t -> rsp: ipc_block_val_t */
    IPC_CMD_BLOCK_VAL     = 0x22,
    IPC_CMD_FLUSH_WORLD   = 0x30,
    IPC_CMD_ACK           = 0x7E,
    IPC_CMD_ERR           = 0x7F,
} ipc_cmd_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;       /* IPC_MAGIC */
    uint16_t cmd;         /* ipc_cmd_t */
    uint16_t seq;         /* rolling sequence number */
    uint16_t payload_len; /* bytes following header (<= IPC_MAX_PAYLOAD) */
    uint16_t crc16;       /* CRC-16/CCITT-FALSE over payload */
} ipc_hdr_t;

typedef struct __attribute__((packed)) {
    int32_t  chunk_x;
    int32_t  chunk_z;
    uint32_t seed;
    uint8_t  flags;       /* bit0: force regenerate, bit1: include skylight */
    uint8_t  reserved[3];
} ipc_chunk_req_t;

typedef struct __attribute__((packed)) {
    int32_t  chunk_x;
    int32_t  chunk_z;
    uint16_t rle_len;     /* encoded section/block buffer length */
    uint16_t flags;
} ipc_chunk_rsp_hdr_t;

typedef struct __attribute__((packed)) {
    int32_t  x;
    int16_t  y;
    int32_t  z;
    uint16_t block_state_id;
} ipc_block_set_t;

typedef struct __attribute__((packed)) {
    int32_t x;
    int16_t y;
    int32_t z;
} ipc_block_get_t;

typedef struct __attribute__((packed)) {
    int32_t  x;
    int16_t  y;
    int32_t  z;
    uint16_t block_state_id;
} ipc_block_val_t;

/* ==========================================================================
 * 2. ESP32-C6 SPI TCP Bridge Protocol (U1 <-> U7)
 * Full-duplex fixed-max transaction framing for TCP port 25565 (up to 4 clients)
 * ========================================================================== */
#define BRIDGE_MAX_CLIENTS   4
#define BRIDGE_MAX_FRAME     1500U
#define BRIDGE_SYNC_BYTE     0xA5

typedef enum {
    BRIDGE_MSG_NOP        = 0x00,
    BRIDGE_MSG_CONN_OPEN  = 0x01, /* C6 -> A: new TCP client accepted on conn_id */
    BRIDGE_MSG_CONN_CLOSE = 0x02, /* either: close TCP client conn_id */
    BRIDGE_MSG_TCP_DATA   = 0x03, /* either: raw Minecraft TCP bytes */
    BRIDGE_MSG_WIFI_STAT  = 0x04, /* C6 -> A: payload[0]=connected, [1..4]=IPv4 */
} bridge_msg_t;

typedef struct __attribute__((packed)) {
    uint8_t  sync;     /* BRIDGE_SYNC_BYTE */
    uint8_t  type;     /* bridge_msg_t */
    uint8_t  conn_id;  /* 0..BRIDGE_MAX_CLIENTS-1 */
    uint8_t  reserved;
    uint16_t len;      /* payload length in bytes (little-endian) */
} bridge_hdr_t;

static inline uint16_t ipc_crc16_ccitt(const uint8_t *data, uint32_t len) {
    uint16_t crc = 0xFFFFU;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

#ifdef __cplusplus
}
#endif
