/*
 * ESP32-C6-MINI-1 (U7) Wi-Fi 6 TCP:25565 <-> SPI Slave Bridge
 * Exact PCB pin mapping:
 *   IO6  (U7.15) = SPI_CLK
 *   IO7  (U7.16) = SPI_MOSI
 *   IO2  (U7.5)  = SPI_MISO
 *   IO18 (U7.24) = SPI_CS
 *   IO3  (U7.6)  = HANDSHAKE (output to MCU A: high when slave buffer queued)
 *   IO4  (U7.9)  = DATA_REQ  (output to MCU A: high when TCP data ready)
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/spi_slave.h"
#include "driver/gpio.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"

#include "../../common/ipc_protocol.h"
#include "../../common/board_pins.h"

#if __has_include("wifi_credentials.h")
  #include "wifi_credentials.h"
#else
  #define WIFI_SSID "YOUR_WIFI_SSID"
  #define WIFI_PASS "YOUR_WIFI_PASSWORD"
#endif
#define MC_TCP_PORT     25565

static const char *TAG = "c6_bridge";
static int g_clients[BRIDGE_MAX_CLIENTS] = { -1, -1, -1, -1 };
static volatile uint8_t s_wifi_stat_pending = 0;
static uint8_t s_wifi_stat_payload[5] = { 0, 0, 0, 0, 0 };

WORD_ALIGNED_ATTR static uint8_t s_spi_tx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];
WORD_ALIGNED_ATTR static uint8_t s_spi_rx[sizeof(bridge_hdr_t) + BRIDGE_MAX_FRAME];

static void set_handshake_cb(spi_slave_transaction_t *t) {
    (void)t;
    gpio_set_level(C6_GPIO_HANDSHAKE, 1);
}
static void clr_handshake_cb(spi_slave_transaction_t *t) {
    (void)t;
    gpio_set_level(C6_GPIO_HANDSHAKE, 0);
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_wifi_stat_payload[0] = 0;
        memset(&s_wifi_stat_payload[1], 0, 4);
        s_wifi_stat_pending = 1;
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)data;
        s_wifi_stat_payload[0] = 1;
        memcpy(&s_wifi_stat_payload[1], &ev->ip_info.ip.addr, 4);
        s_wifi_stat_pending = 1;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&ev->ip_info.ip));
    }
}

static void wifi_init_sta(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    wifi_config_t wcfg = { 0 };
    strncpy((char *)wcfg.sta.ssid, WIFI_SSID, sizeof(wcfg.sta.ssid) - 1);
    strncpy((char *)wcfg.sta.password, WIFI_PASS, sizeof(wcfg.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wcfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());
    ESP_LOGI(TAG, "Connecting to Wi-Fi SSID=%s", WIFI_SSID);
}

static void spi_bridge_init(void) {
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << C6_GPIO_HANDSHAKE) | (1ULL << C6_GPIO_DATA_REQ),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(C6_GPIO_HANDSHAKE, 0);
    gpio_set_level(C6_GPIO_DATA_REQ, 0);

    spi_bus_config_t bus = {
        .mosi_io_num = C6_GPIO_SPI_MOSI,
        .miso_io_num = C6_GPIO_SPI_MISO,
        .sclk_io_num = C6_GPIO_SPI_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(s_spi_tx),
    };
    spi_slave_interface_config_t slv = {
        .mode = 0,
        .spics_io_num = C6_GPIO_SPI_CS,
        .queue_size = 2,
        .post_setup_cb = set_handshake_cb,
        .post_trans_cb = clr_handshake_cb,
    };
    ESP_ERROR_CHECK(spi_slave_initialize(SPI2_HOST, &bus, &slv, SPI_DMA_CH_AUTO));
}

static void bridge_xfer_once(uint8_t msg_type, uint8_t conn_id, const uint8_t *data, uint16_t len) {
    bridge_hdr_t *th = (bridge_hdr_t *)s_spi_tx;
    th->sync     = BRIDGE_SYNC_BYTE;
    th->type     = msg_type;
    th->conn_id  = conn_id;
    th->reserved = 0;
    th->len      = len;
    if (len > 0 && data) {
        memcpy(s_spi_tx + sizeof(*th), data, len);
    }

    spi_slave_transaction_t t = {
        .length    = sizeof(s_spi_tx) * 8,
        .tx_buffer = s_spi_tx,
        .rx_buffer = s_spi_rx,
    };
    if (msg_type != BRIDGE_MSG_NOP) {
        gpio_set_level(C6_GPIO_DATA_REQ, 1);
    }
    esp_err_t err = spi_slave_transmit(SPI2_HOST, &t, pdMS_TO_TICKS(50));
    gpio_set_level(C6_GPIO_DATA_REQ, 0);
    if (err != ESP_OK) return;

    const bridge_hdr_t *rh = (const bridge_hdr_t *)s_spi_rx;
    if (rh->sync == BRIDGE_SYNC_BYTE && rh->conn_id < BRIDGE_MAX_CLIENTS) {
        int fd = g_clients[rh->conn_id];
        if (rh->type == BRIDGE_MSG_TCP_DATA && fd >= 0 && rh->len > 0 && rh->len <= BRIDGE_MAX_FRAME) {
            send(fd, s_spi_rx + sizeof(*rh), rh->len, 0);
        } else if (rh->type == BRIDGE_MSG_CONN_CLOSE && fd >= 0) {
            close(fd);
            g_clients[rh->conn_id] = -1;
        }
    }
}

static void tcp_server_task(void *arg) {
    (void)arg;
    int srv = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(MC_TCP_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    bind(srv, (struct sockaddr *)&addr, sizeof(addr));
    listen(srv, BRIDGE_MAX_CLIENTS);
    fcntl(srv, F_SETFL, O_NONBLOCK);
    ESP_LOGI(TAG, "Minecraft TCP:%d bridge listening", MC_TCP_PORT);

    static uint8_t rx_chunk[BRIDGE_MAX_FRAME];
    for (;;) {
        int cfd = accept(srv, NULL, NULL);
        if (cfd >= 0) {
            fcntl(cfd, F_SETFL, O_NONBLOCK);
            int slot = -1;
            for (int i = 0; i < BRIDGE_MAX_CLIENTS; i++) {
                if (g_clients[i] < 0) { g_clients[i] = cfd; slot = i; break; }
            }
            if (slot >= 0) {
                bridge_xfer_once(BRIDGE_MSG_CONN_OPEN, (uint8_t)slot, NULL, 0);
            } else {
                close(cfd);
            }
        }

        bool forwarded = false;
        for (int i = 0; i < BRIDGE_MAX_CLIENTS; i++) {
            if (g_clients[i] < 0) continue;
            int n = recv(g_clients[i], rx_chunk, sizeof(rx_chunk), 0);
            if (n > 0) {
                bridge_xfer_once(BRIDGE_MSG_TCP_DATA, (uint8_t)i, rx_chunk, (uint16_t)n);
                forwarded = true;
            } else if (n == 0) {
                close(g_clients[i]);
                g_clients[i] = -1;
                bridge_xfer_once(BRIDGE_MSG_CONN_CLOSE, (uint8_t)i, NULL, 0);
                forwarded = true;
            }
        }
        if (s_wifi_stat_pending) {
            s_wifi_stat_pending = 0;
            bridge_xfer_once(BRIDGE_MSG_WIFI_STAT, 0, s_wifi_stat_payload, sizeof(s_wifi_stat_payload));
            forwarded = true;
        }
        if (!forwarded) {
            bridge_xfer_once(BRIDGE_MSG_NOP, 0, NULL, 0);
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
}

void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    spi_bridge_init();
    wifi_init_sta();
    xTaskCreate(tcp_server_task, "mc_tcp", 6144, NULL, 5, NULL);
}
