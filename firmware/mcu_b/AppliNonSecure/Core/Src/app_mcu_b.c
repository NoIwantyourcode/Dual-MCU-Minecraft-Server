/*
 * MCU B (U4 - STM32N657L0H3Q) application layer for AppliNonSecure
 * Called from CubeMX main.c USER CODE blocks:
 *   - app_mcu_b_init()  in USER CODE BEGIN 2
 *   - app_mcu_b_loop()  in USER CODE BEGIN WHILE
 *
 * Role: Dedicated chunk generator & block-delta worker for MCU A (U1)
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "main.h"
#include "board_pins.h"
#include "ipc_protocol.h"
#include "parallel_bus.h"
#include "ext_mem.h"

static uint8_t g_rx_buf[IPC_MAX_PAYLOAD];
static uint8_t g_tx_buf[IPC_MAX_PAYLOAD];

#define MAX_BLOCK_DELTAS 4096
typedef struct {
    int32_t  x;
    int16_t  y;
    int32_t  z;
    uint16_t state;
    uint8_t  used;
} block_delta_t;

static block_delta_t g_deltas[MAX_BLOCK_DELTAS];

static uint32_t delta_hash(int32_t x, int16_t y, int32_t z) {
    uint32_t h = (uint32_t)x * 73856093U ^ (uint32_t)y * 19349663U ^ (uint32_t)z * 83492791U;
    return h & (MAX_BLOCK_DELTAS - 1U);
}

static bool delta_set(int32_t x, int16_t y, int32_t z, uint16_t state) {
    uint32_t idx = delta_hash(x, y, z);
    for (uint32_t n = 0; n < MAX_BLOCK_DELTAS; n++) {
        block_delta_t *e = &g_deltas[(idx + n) & (MAX_BLOCK_DELTAS - 1U)];
        if (!e->used || (e->x == x && e->y == y && e->z == z)) {
            e->x = x; e->y = y; e->z = z; e->state = state; e->used = 1U;
            return true;
        }
    }
    return false;
}

static uint16_t delta_get(int32_t x, int16_t y, int32_t z, uint16_t fallback_state) {
    uint32_t idx = delta_hash(x, y, z);
    for (uint32_t n = 0; n < MAX_BLOCK_DELTAS; n++) {
        const block_delta_t *e = &g_deltas[(idx + n) & (MAX_BLOCK_DELTAS - 1U)];
        if (!e->used) break;
        if (e->x == x && e->y == y && e->z == z) return e->state;
    }
    return fallback_state;
}

__attribute__((weak)) uint16_t bareiron_generate_chunk_rle(int32_t cx, int32_t cz,
                                                           uint32_t seed,
                                                           uint8_t *out_buf,
                                                           uint16_t max_len) {
    if (max_len < 256U) return 0;
    for (int lz = 0; lz < 16; lz++) {
        for (int lx = 0; lx < 16; lx++) {
            uint32_t wx = (uint32_t)(cx * 16 + lx);
            uint32_t wz = (uint32_t)(cz * 16 + lz);
            uint32_t n  = (wx * 374761393U + wz * 668265263U + seed * 1442695041U);
            n = (n ^ (n >> 13)) * 1274126177U;
            out_buf[lz * 16 + lx] = (uint8_t)(64U + (n & 0x07U));
        }
    }
    return 256U;
}

#ifdef STM32_DUAL_MCU
#include "worldgen.h"

uint8_t bareiron_worker_build_section(int cx, int cy, int cz,
                                      uint32_t seed, uint8_t out_sec[4096]) {
    (void)seed;
    uint8_t flag = buildChunkSection(cx, cy, cz);
    memcpy(out_sec, chunk_section, 4096U);
    return flag;
}
#else
__attribute__((weak)) uint8_t bareiron_worker_build_section(int cx, int cy, int cz,
                                                            uint32_t seed, uint8_t out_sec[4096]) {
    /* Weak test pattern until bareiron src/worldgen.c + registries are linked.
     * Writes solid stone (id=1) below surface height so clients can stand on it. */
    memset(out_sec, 0, 4096);
    for (int lz = 0; lz < 16; lz++) {
        for (int lx = 0; lx < 16; lx++) {
            uint32_t wx = (uint32_t)(cx * 16 + lx);
            uint32_t wz = (uint32_t)(cz * 16 + lz);
            uint32_t h  = (wx * 374761393U + wz * 668265263U + seed * 1442695041U);
            h = (h ^ (h >> 13)) * 1274126177U;
            int surface_y = 64 + (int)(h & 0x07U);
            for (int ly = 0; ly < 16; ly++) {
                int wy = cy * 16 + ly;
                if (wy <= surface_y) {
                    out_sec[(ly << 8) | (lz << 4) | lx] = (wy == surface_y) ? 2U : 1U;
                }
            }
        }
    }
    return 1U;
}
#endif

static void handle_command(const ipc_hdr_t *hdr, const uint8_t *payload) {
    switch (hdr->cmd) {
        case IPC_CMD_PING:
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_PONG, hdr->seq, NULL, 0, 20U);
            break;

        case IPC_CMD_GEN_CHUNK: {
            if (hdr->payload_len < sizeof(ipc_chunk_req_t)) {
                parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
                break;
            }
            const ipc_chunk_req_t *req = (const ipc_chunk_req_t *)payload;
            ipc_chunk_rsp_hdr_t *rsp = (ipc_chunk_rsp_hdr_t *)g_tx_buf;
            uint16_t rle_len = bareiron_generate_chunk_rle(
                req->chunk_x, req->chunk_z, req->seed,
                g_tx_buf + sizeof(*rsp),
                (uint16_t)(sizeof(g_tx_buf) - sizeof(*rsp))
            );
            rsp->chunk_x = req->chunk_x;
            rsp->chunk_z = req->chunk_z;
            rsp->rle_len = rle_len;
            rsp->flags   = 0;
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_CHUNK_DATA, hdr->seq,
                                    g_tx_buf, (uint16_t)(sizeof(*rsp) + rle_len), 100U);
            break;
        }

        case IPC_CMD_BUILD_SECTION: {
            /* Delegates to bareiron's buildChunkSection(cx, cy, cz) when linked */
            typedef struct __attribute__((packed)) {
                int32_t  cx;
                int32_t  cy;
                int32_t  cz;
                uint32_t seed;
            } sec_req_t;
            if (hdr->payload_len < sizeof(sec_req_t)) {
                parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
                break;
            }
            const sec_req_t *req = (const sec_req_t *)payload;
            extern uint8_t bareiron_worker_build_section(int cx, int cy, int cz,
                                                         uint32_t seed, uint8_t out_sec[4096]);
            uint8_t flag = bareiron_worker_build_section(req->cx, req->cy, req->cz,
                                                         req->seed, g_tx_buf + 1);
            g_tx_buf[0] = flag;
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_SECTION_DATA, hdr->seq,
                                    g_tx_buf, (uint16_t)(1U + 4096U), 200U);
            break;
        }

        case IPC_CMD_SET_BLOCK: {
            if (hdr->payload_len < sizeof(ipc_block_set_t)) {
                parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
                break;
            }
            const ipc_block_set_t *req = (const ipc_block_set_t *)payload;
            bool ok = delta_set(req->x, req->y, req->z, req->block_state_id);
            parallel_bus_send_frame(BUS_ROLE_MCU_B, ok ? IPC_CMD_ACK : IPC_CMD_ERR,
                                    hdr->seq, NULL, 0, 20U);
            break;
        }

        case IPC_CMD_GET_BLOCK: {
            if (hdr->payload_len < sizeof(ipc_block_get_t)) {
                parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
                break;
            }
            const ipc_block_get_t *req = (const ipc_block_get_t *)payload;
            ipc_block_val_t val = {
                req->x, req->y, req->z, delta_get(req->x, req->y, req->z, 0)
            };
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_BLOCK_VAL, hdr->seq,
                                    &val, (uint16_t)sizeof(val), 20U);
            break;
        }

        case IPC_CMD_FLUSH_WORLD: {
            bool ok = ext_mem_flash_save_deltas(g_deltas, MAX_BLOCK_DELTAS,
                                                (uint16_t)sizeof(block_delta_t));
            parallel_bus_send_frame(BUS_ROLE_MCU_B, ok ? IPC_CMD_ACK : IPC_CMD_ERR,
                                    hdr->seq, NULL, 0, 20U);
            break;
        }

        default:
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
            break;
    }
}

void app_mcu_b_init(void) {
    parallel_bus_init(BUS_ROLE_MCU_B);
    memset(g_deltas, 0, sizeof(g_deltas));
    ext_mem_init();
    uint32_t loaded = 0;
    (void)ext_mem_flash_load_deltas(g_deltas, MAX_BLOCK_DELTAS,
                                    (uint16_t)sizeof(block_delta_t), &loaded);
}

void app_mcu_b_loop(void) {
    ipc_hdr_t hdr;
    if (parallel_bus_recv_frame(BUS_ROLE_MCU_B, &hdr, g_rx_buf, sizeof(g_rx_buf), 1000U)) {
        handle_command(&hdr, g_rx_buf);
    }
}
