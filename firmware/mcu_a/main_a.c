/*
 * MCU A (U1 - STM32N657L0H3Q) firmware entry point
 * Role: Network host + bareiron (Minecraft 1.21.8 / protocol 772) game loop
 *
 * Interfaces:
 *   - SPI1 + control lines -> U7 (ESP32-C6-MINI-1) Wi-Fi 6 TCP:25565 bridge
 *   - 16-bit parallel bus  -> U4 (MCU B) chunk-generation & world worker
 *   - U2 (MT25QU)          -> QSPI NOR Flash
 *   - U3 (APS6404L)        -> QSPI PSRAM (packet buffers / player state)
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32n6xx_hal.h"
#include "board_pins.h"
#include "ipc_protocol.h"
#include "parallel_bus.h"

/* External SPI1 handle configured by CubeMX / platform init:
 *   PA5=SCK, PA6=MISO, PA7=MOSI, PA4=software CS, 8-bit, Mode 0, <= 20 MHz */
extern SPI_HandleTypeDef hspi1;
extern void SystemClock_Config(void);
extern void MX_SPI1_Init(void);

static uint16_t g_ipc_seq = 1;
static uint8_t  g_ipc_rx[IPC_MAX_PAYLOAD];
static uint8_t  g_spi_tx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];
static uint8_t  g_spi_rx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];

/* Hooks implemented when linking p2r3/bareiron sources */
extern void bareiron_init(void);
extern void bareiron_tick_20hz(void);
extern void bareiron_on_tcp_open(uint8_t conn_id);
extern void bareiron_on_tcp_close(uint8_t conn_id);
extern void bareiron_on_tcp_data(uint8_t conn_id, const uint8_t *data, uint16_t len);

/* Default weak stubs so this file compiles standalone before bareiron is linked */
__attribute__((weak)) void bareiron_init(void) {}
__attribute__((weak)) void bareiron_tick_20hz(void) {}
__attribute__((weak)) void bareiron_on_tcp_open(uint8_t conn_id) { (void)conn_id; }
__attribute__((weak)) void bareiron_on_tcp_close(uint8_t conn_id) { (void)conn_id; }
__attribute__((weak)) void bareiron_on_tcp_data(uint8_t conn_id, const uint8_t *d, uint16_t l) {
    (void)conn_id; (void)d; (void)l;
}

static void esp_bridge_gpio_init(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef g = {0};

    /* PA4: CS (active low, idle high), PA2: ESP_EN (hold high to run) */
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Pin   = ESP_SPI_CS_PIN | ESP_EN_PIN;
    HAL_GPIO_Init(GPIOA, &g);
    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_RESET);

    /* PA0: HANDSHAKE (input from C6), PA1: DATA_REQ (input from C6) */
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLDOWN;
    g.Pin  = ESP_HANDSHAKE_PIN | ESP_DATA_REQ_PIN;
    HAL_GPIO_Init(GPIOA, &g);
}

static void esp_bridge_reset(void) {
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_SET);
    HAL_Delay(250); /* Allow ESP32-C6 ROM + ESP-IDF app boot */
}

/* Send a TCP payload to a client via the ESP32-C6 SPI bridge */
bool bridge_send_tcp(uint8_t conn_id, const uint8_t *data, uint16_t len) {
    if (conn_id >= BRIDGE_MAX_CLIENTS || len > BRIDGE_MAX_FRAME) {
        return false;
    }
    bridge_hdr_t *hdr = (bridge_hdr_t *)g_spi_tx;
    hdr->sync     = BRIDGE_SYNC_BYTE;
    hdr->type     = BRIDGE_MSG_TCP_DATA;
    hdr->conn_id  = conn_id;
    hdr->reserved = 0;
    hdr->len      = len;
    if (len > 0) {
        memcpy(g_spi_tx + sizeof(*hdr), data, len);
    }

    uint32_t t0 = HAL_GetTick();
    while (HAL_GPIO_ReadPin(ESP_HANDSHAKE_PORT, ESP_HANDSHAKE_PIN) == GPIO_PIN_RESET) {
        if ((HAL_GetTick() - t0) > 20U) return false;
    }

    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_RESET);
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(&hspi1, g_spi_tx, g_spi_rx,
                                                   (uint16_t)sizeof(g_spi_tx), 50U);
    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_SET);
    if (st != HAL_OK) return false;

    const bridge_hdr_t *rh = (const bridge_hdr_t *)g_spi_rx;
    if (rh->sync == BRIDGE_SYNC_BYTE && rh->len <= BRIDGE_MAX_FRAME) {
        if (rh->type == BRIDGE_MSG_CONN_OPEN)  bareiron_on_tcp_open(rh->conn_id);
        if (rh->type == BRIDGE_MSG_CONN_CLOSE) bareiron_on_tcp_close(rh->conn_id);
        if (rh->type == BRIDGE_MSG_TCP_DATA && rh->len > 0) {
            bareiron_on_tcp_data(rh->conn_id, g_spi_rx + sizeof(*rh), rh->len);
        }
    }
    return true;
}

static void bridge_poll(void) {
    if (HAL_GPIO_ReadPin(ESP_DATA_REQ_PORT, ESP_DATA_REQ_PIN) == GPIO_PIN_RESET) {
        return;
    }
    bridge_hdr_t *hdr = (bridge_hdr_t *)g_spi_tx;
    hdr->sync = BRIDGE_SYNC_BYTE;
    hdr->type = BRIDGE_MSG_NOP;
    hdr->conn_id = 0;
    hdr->reserved = 0;
    hdr->len = 0;

    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_RESET);
    if (HAL_SPI_TransmitReceive(&hspi1, g_spi_tx, g_spi_rx,
                                (uint16_t)sizeof(g_spi_tx), 50U) == HAL_OK) {
        const bridge_hdr_t *rh = (const bridge_hdr_t *)g_spi_rx;
        if (rh->sync == BRIDGE_SYNC_BYTE && rh->len <= BRIDGE_MAX_FRAME) {
            if (rh->type == BRIDGE_MSG_CONN_OPEN)  bareiron_on_tcp_open(rh->conn_id);
            if (rh->type == BRIDGE_MSG_CONN_CLOSE) bareiron_on_tcp_close(rh->conn_id);
            if (rh->type == BRIDGE_MSG_TCP_DATA && rh->len > 0) {
                bareiron_on_tcp_data(rh->conn_id, g_spi_rx + sizeof(*rh), rh->len);
            }
        }
    }
    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_SET);
}

/* --------------------------------------------------------------------------
 * Remote World / Chunk API offloaded to MCU B (U4)
 * Call these from bareiron's chunk streaming & block-interaction code.
 * -------------------------------------------------------------------------- */
bool mcu_b_ping(void) {
    ipc_hdr_t rh = {0};
    uint16_t seq = g_ipc_seq++;
    if (!parallel_bus_send_frame(BUS_ROLE_MCU_A, IPC_CMD_PING, seq, NULL, 0, 20U)) {
        return false;
    }
    return parallel_bus_recv_frame(BUS_ROLE_MCU_A, &rh, g_ipc_rx, sizeof(g_ipc_rx), 20U)
           && rh.cmd == IPC_CMD_PONG && rh.seq == seq;
}

bool mcu_b_request_chunk(int32_t cx, int32_t cz, uint32_t seed,
                         uint8_t *out_rle, uint16_t max_len, uint16_t *out_len) {
    ipc_chunk_req_t req = {
        .chunk_x = cx,
        .chunk_z = cz,
        .seed    = seed,
        .flags   = 0x02U, /* include skylight */
    };
    ipc_hdr_t rh = {0};
    uint16_t seq = g_ipc_seq++;
    if (!parallel_bus_send_frame(BUS_ROLE_MCU_A, IPC_CMD_GEN_CHUNK, seq,
                                 &req, (uint16_t)sizeof(req), 25U)) {
        return false;
    }
    if (!parallel_bus_recv_frame(BUS_ROLE_MCU_A, &rh, g_ipc_rx, sizeof(g_ipc_rx), 250U)) {
        return false;
    }
    if (rh.cmd != IPC_CMD_CHUNK_DATA || rh.payload_len < sizeof(ipc_chunk_rsp_hdr_t)) {
        return false;
    }
    const ipc_chunk_rsp_hdr_t *ch = (const ipc_chunk_rsp_hdr_t *)g_ipc_rx;
    if (ch->rle_len > max_len || (sizeof(*ch) + ch->rle_len) > rh.payload_len) {
        return false;
    }
    memcpy(out_rle, g_ipc_rx + sizeof(*ch), ch->rle_len);
    *out_len = ch->rle_len;
    return true;
}

bool mcu_b_set_block(int32_t x, int16_t y, int32_t z, uint16_t block_state_id) {
    ipc_block_set_t req = { x, y, z, block_state_id };
    ipc_hdr_t rh = {0};
    uint16_t seq = g_ipc_seq++;
    if (!parallel_bus_send_frame(BUS_ROLE_MCU_A, IPC_CMD_SET_BLOCK, seq,
                                 &req, (uint16_t)sizeof(req), 25U)) {
        return false;
    }
    return parallel_bus_recv_frame(BUS_ROLE_MCU_A, &rh, g_ipc_rx, sizeof(g_ipc_rx), 25U)
           && rh.cmd == IPC_CMD_ACK;
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_SPI1_Init();
    esp_bridge_gpio_init();
    parallel_bus_init(BUS_ROLE_MCU_A);

    esp_bridge_reset();
    (void)mcu_b_ping(); /* Confirm MCU B worker is online */

    bareiron_init();

    uint32_t next_tick = HAL_GetTick() + 50U; /* 20 TPS = 50 ms per tick */
    for (;;) {
        bridge_poll();
        uint32_t now = HAL_GetTick();
        if ((int32_t)(now - next_tick) >= 0) {
            next_tick += 50U;
            bareiron_tick_20hz();
        }
    }
}
