/*
 * bareiron networking & timing port for MCU A (U1 - STM32N657L0H3Q)
 * Bridges bareiron's recv_all() / send_all() / get_program_time() directly onto
 * the ESP32-C6-MINI-1 (U7) SPI1 TCP:25565 multiplexer.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include "main.h"
#include "ipc_protocol.h"

extern bool bridge_send_tcp(uint8_t conn_id, const uint8_t *data, uint16_t len);
extern void bridge_poll(void); /* Call from app_mcu_a.c while waiting on RX */

/* Per-client RX ring buffer (4 clients x 4 KiB = 16 KiB SRAM) */
#define RX_RING_SIZE 4096U

typedef struct {
    uint8_t  buf[RX_RING_SIZE];
    uint16_t head;
    uint16_t tail;
    uint8_t  open;
} tcp_slot_t;

static tcp_slot_t g_slots[BRIDGE_MAX_CLIENTS];

static inline uint16_t slot_avail(const tcp_slot_t *s) {
    return (uint16_t)((s->head - s->tail) & (RX_RING_SIZE - 1U));
}

static inline uint16_t slot_free(const tcp_slot_t *s) {
    return (uint16_t)((RX_RING_SIZE - 1U) - slot_avail(s));
}

/* Called by app_mcu_a.c on BRIDGE_MSG_CONN_OPEN */
void bareiron_on_tcp_open(uint8_t conn_id) {
    if (conn_id >= BRIDGE_MAX_CLIENTS) return;
    g_slots[conn_id].head = 0;
    g_slots[conn_id].tail = 0;
    g_slots[conn_id].open = 1U;
}

/* Called by app_mcu_a.c on BRIDGE_MSG_CONN_CLOSE */
void bareiron_on_tcp_close(uint8_t conn_id) {
    if (conn_id >= BRIDGE_MAX_CLIENTS) return;
    g_slots[conn_id].open = 0U;
}

/* Called by app_mcu_a.c on BRIDGE_MSG_TCP_DATA */
void bareiron_on_tcp_data(uint8_t conn_id, const uint8_t *data, uint16_t len) {
    if (conn_id >= BRIDGE_MAX_CLIENTS || !data || len == 0) return;
    tcp_slot_t *s = &g_slots[conn_id];
    uint16_t n = len;
    if (n > slot_free(s)) {
        n = slot_free(s);
    }
    for (uint16_t i = 0; i < n; i++) {
        s->buf[s->head] = data[i];
        s->head = (uint16_t)((s->head + 1U) & (RX_RING_SIZE - 1U));
    }
}

/* Matches bareiron/include/tools.h: microseconds since boot */
int64_t get_program_time(void) {
    return (int64_t)HAL_GetTick() * 1000LL;
}

/* Matches bareiron/include/tools.h: non-blocking/timed read over SPI bridge */
ssize_t bareiron_port_recv_all(int client_fd, void *buf, size_t n, uint8_t require_first) {
    if (client_fd < 0 || client_fd >= BRIDGE_MAX_CLIENTS || !buf) {
        return -1;
    }
    tcp_slot_t *s = &g_slots[client_fd];
    uint8_t *dst = (uint8_t *)buf;
    size_t got = 0;

    if (require_first && slot_avail(s) == 0) {
        return s->open ? 0 : -1;
    }

    int64_t deadline_us = get_program_time() + 15000000LL; /* NETWORK_TIMEOUT_TIME */
    while (got < n) {
        if (slot_avail(s) > 0) {
            dst[got++] = s->buf[s->tail];
            s->tail = (uint16_t)((s->tail + 1U) & (RX_RING_SIZE - 1U));
            deadline_us = get_program_time() + 15000000LL;
            continue;
        }
        if (!s->open) {
            return (got > 0) ? (ssize_t)got : -1;
        }
        if (get_program_time() >= deadline_us) {
            return -1;
        }
        bridge_poll(); /* Pump incoming SPI frames while waiting for bytes */
    }
    return (ssize_t)got;
}

/* Matches bareiron/include/tools.h: chunked write over SPI bridge */
ssize_t bareiron_port_send_all(int client_fd, const void *buf, ssize_t len) {
    if (client_fd < 0 || client_fd >= BRIDGE_MAX_CLIENTS || !buf || len < 0) {
        return -1;
    }
    const uint8_t *src = (const uint8_t *)buf;
    ssize_t sent = 0;
    while (sent < len) {
        uint16_t chunk = (uint16_t)((len - sent) > BRIDGE_MAX_FRAME ? BRIDGE_MAX_FRAME : (len - sent));
        if (!bridge_send_tcp((uint8_t)client_fd, src + sent, chunk)) {
            return -1;
        }
        sent += chunk;
    }
    return sent;
}
