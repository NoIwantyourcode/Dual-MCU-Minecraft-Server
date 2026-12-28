/*
 * MCU A (U1 - STM32N657L0H3Q) application layer for AppliNonSecure
 * Called from CubeMX main.c USER CODE blocks:
 *   - app_mcu_a_init()  in USER CODE BEGIN 2
 *   - app_mcu_a_loop()  in USER CODE BEGIN WHILE
 *
 * Role: Network host + bareiron (Minecraft 1.21.8 / protocol 772) 20 TPS loop
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "main.h"
#include "board_pins.h"
#include "ipc_protocol.h"
#include "parallel_bus.h"

extern SPI_HandleTypeDef hspi1;

static uint16_t g_ipc_seq = 1;
static uint32_t g_next_tick_ms = 0;
static uint8_t  g_ipc_rx[IPC_MAX_PAYLOAD];
static uint8_t  g_spi_tx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];
static uint8_t  g_spi_rx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];

/* Hooks implemented when linking p2r3/bareiron sources */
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

    /* PA4: SPI_CS (active low, idle high), PA2: ESP_EN (active high) */
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Pin   = ESP_SPI_CS_PIN | ESP_EN_PIN;
    HAL_GPIO_Init(GPIOA, &g);
    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_RESET);

    /* PA0: HANDSHAKE (from C6), PA1: DATA_REQ (from C6) */
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLDOWN;
    g.Pin  = ESP_HANDSHAKE_PIN | ESP_DATA_REQ_PIN;
    HAL_GPIO_Init(GPIOA, &g);
}

static void esp_bridge_reset(void) {
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(ESP_EN_PORT, ESP_EN_PIN, GPIO_PIN_SET);
    HAL_Delay(250);
}

static uint8_t g_wifi_connected = 0;
static uint8_t g_wifi_ip[4] = {0, 0, 0, 0};

static void handle_bridge_rx(const uint8_t *buf) {
    const bridge_hdr_t *rh = (const bridge_hdr_t *)buf;
    if (rh->sync != BRIDGE_SYNC_BYTE || rh->len > BRIDGE_MAX_FRAME) {
        return;
    }
    if (rh->type == BRIDGE_MSG_CONN_OPEN) {
        bareiron_on_tcp_open(rh->conn_id);
    } else if (rh->type == BRIDGE_MSG_CONN_CLOSE) {
        bareiron_on_tcp_close(rh->conn_id);
    } else if (rh->type == BRIDGE_MSG_TCP_DATA && rh->len > 0) {
        bareiron_on_tcp_data(rh->conn_id, buf + sizeof(*rh), rh->len);
    } else if (rh->type == BRIDGE_MSG_WIFI_STAT && rh->len >= 5U) {
        g_wifi_connected = buf[sizeof(*rh)];
        memcpy(g_wifi_ip, buf + sizeof(*rh) + 1U, 4U);
    }
}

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
    if (len > 0 && data) {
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

    handle_bridge_rx(g_spi_rx);
    return true;
}

void bridge_poll(void) {
    if (HAL_GPIO_ReadPin(ESP_DATA_REQ_PORT, ESP_DATA_REQ_PIN) == GPIO_PIN_RESET) {
        return;
    }
    bridge_hdr_t *hdr = (bridge_hdr_t *)g_spi_tx;
    hdr->sync     = BRIDGE_SYNC_BYTE;
    hdr->type     = BRIDGE_MSG_NOP;
    hdr->conn_id  = 0;
    hdr->reserved = 0;
    hdr->len      = 0;

    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_RESET);
    if (HAL_SPI_TransmitReceive(&hspi1, g_spi_tx, g_spi_rx,
                                (uint16_t)sizeof(g_spi_tx), 50U) == HAL_OK) {
        handle_bridge_rx(g_spi_rx);
    }
    HAL_GPIO_WritePin(ESP_SPI_CS_PORT, ESP_SPI_CS_PIN, GPIO_PIN_SET);
}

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
    ipc_chunk_req_t req = { cx, cz, seed, 0x02U, {0, 0, 0} };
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

void app_mcu_a_init(void) {
    /* Force 8-bit SPI byte transfers for the ESP32-C6 bridge */
    if (hspi1.Init.DataSize != SPI_DATASIZE_8BIT) {
        hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
        HAL_SPI_Init(&hspi1);
    }
    esp_bridge_gpio_init();
    parallel_bus_init(BUS_ROLE_MCU_A);
    esp_bridge_reset();
    (void)mcu_b_ping();
    bareiron_init();
    g_next_tick_ms = HAL_GetTick() + 50U;
}

void app_mcu_a_loop(void) {
    bridge_poll();
    uint32_t now = HAL_GetTick();
    if ((int32_t)(now - g_next_tick_ms) >= 0) {
        g_next_tick_ms += 50U;
        bareiron_tick_20hz();
    }
}
