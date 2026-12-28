/*
 * MCU B (U4 - STM32N657L0H3Q) firmware entry point
 * Role: Dedicated world / chunk generation & block-delta worker for MCU A (U1)
 *
 * Interfaces:
 *   - 16-bit parallel bus -> U1 (MCU A) IPC slave
 *   - U5 (MT25QU)         -> QSPI NOR Flash (persistent block deltas)
 *   - U6 (APS6404L)       -> QSPI PSRAM (chunk cache)
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32n6xx_hal.h"
#include "board_pins.h"
#include "ipc_protocol.h"
#include "parallel_bus.h"

extern void SystemClock_Config(void);

static uint8_t g_rx_buf[IPC_MAX_PAYLOAD];
static uint8_t g_tx_buf[IPC_MAX_PAYLOAD];

/* Lightweight in-RAM block delta table (move to U6 PSRAM once XSPI is enabled) */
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

/* Hook: replace weak default with bareiron's actual chunk generator (src/worldgen.c)
 * Output: compact RLE column/section payload written into out_buf (<= max_len bytes). */
__attribute__((weak)) uint16_t bareiron_generate_chunk_rle(int32_t cx, int32_t cz,
                                                           uint32_t seed,
                                                           uint8_t *out_buf,
                                                           uint16_t max_len) {
    /* Deterministic flat+hill heightmap stub (16x16 surface height bytes) so you
     * can test the dual-MCU bus immediately before linking bareiron worldgen. */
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

        case IPC_CMD_FLUSH_WORLD:
            /* TODO: serialize g_deltas to U5 (MT25QU QSPI NOR Flash) */
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ACK, hdr->seq, NULL, 0, 20U);
            break;

        default:
            parallel_bus_send_frame(BUS_ROLE_MCU_B, IPC_CMD_ERR, hdr->seq, NULL, 0, 20U);
            break;
    }
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    parallel_bus_init(BUS_ROLE_MCU_B);
    memset(g_deltas, 0, sizeof(g_deltas));

    ipc_hdr_t hdr;
    for (;;) {
        if (parallel_bus_recv_frame(BUS_ROLE_MCU_B, &hdr, g_rx_buf, sizeof(g_rx_buf), 1000U)) {
            handle_command(&hdr, g_rx_buf);
        }
    }
}
