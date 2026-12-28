/*
 * Dual-MCU worldgen proxy for MCU A (U1)
 * Implements bareiron's chunk section build & block lookup by delegating
 * over the 16-bit inter-MCU parallel bus to MCU B (U4).
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "ipc_protocol.h"
#include "parallel_bus.h"

/* Matches bareiron/include/worldgen.h */
uint8_t chunk_section[4096];

static uint16_t g_world_seq = 1000;
static uint8_t  g_world_rx[IPC_MAX_PAYLOAD];

/* Delegates bareiron buildChunkSection(cx, cy, cz) to MCU B (U4).
 * Returns sky/non-empty flag byte from MCU B (0xFF on IPC failure). */
uint8_t remote_build_chunk_section(int cx, int cy, int cz, uint32_t seed) {
    struct __attribute__((packed)) {
        int32_t  cx;
        int32_t  cy;
        int32_t  cz;
        uint32_t seed;
    } req = { cx, cy, cz, seed };

    ipc_hdr_t rh = {0};
    uint16_t seq = g_world_seq++;

    if (!parallel_bus_send_frame(BUS_ROLE_MCU_A, IPC_CMD_BUILD_SECTION, seq,
                                 &req, (uint16_t)sizeof(req), 25U)) {
        memset(chunk_section, 0, sizeof(chunk_section));
        return 0;
    }
    if (!parallel_bus_recv_frame(BUS_ROLE_MCU_A, &rh, g_world_rx, sizeof(g_world_rx), 250U)) {
        memset(chunk_section, 0, sizeof(chunk_section));
        return 0;
    }
    if (rh.cmd != IPC_CMD_SECTION_DATA || rh.payload_len < (1U + sizeof(chunk_section))) {
        memset(chunk_section, 0, sizeof(chunk_section));
        return 0;
    }

    uint8_t flags = g_world_rx[0];
    memcpy(chunk_section, g_world_rx + 1, sizeof(chunk_section));
    return flags;
}

uint8_t remote_get_block_at(int x, int y, int z) {
    ipc_block_get_t req = { x, (int16_t)y, z };
    ipc_hdr_t rh = {0};
    uint16_t seq = g_world_seq++;

    if (!parallel_bus_send_frame(BUS_ROLE_MCU_A, IPC_CMD_GET_BLOCK, seq,
                                 &req, (uint16_t)sizeof(req), 25U)) {
        return 0;
    }
    if (!parallel_bus_recv_frame(BUS_ROLE_MCU_A, &rh, g_world_rx, sizeof(g_world_rx), 25U)) {
        return 0;
    }
    if (rh.cmd != IPC_CMD_BLOCK_VAL || rh.payload_len < sizeof(ipc_block_val_t)) {
        return 0;
    }
    const ipc_block_val_t *v = (const ipc_block_val_t *)g_world_rx;
    return (uint8_t)(v->block_state_id & 0xFFU);
}

#ifdef STM32_DUAL_MCU
#include "globals.h"

/* Satisfies bareiron/include/worldgen.h on MCU A (U1) by proxying over the
 * 16-bit parallel bus to MCU B (U4). */
uint8_t buildChunkSection(int cx, int cy, int cz) {
    return remote_build_chunk_section(cx, cy, cz, world_seed);
}

uint8_t getBlockAt(int x, int y, int z) {
    return remote_get_block_at(x, y, z);
}
#endif
