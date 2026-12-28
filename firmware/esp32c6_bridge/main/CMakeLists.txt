idf_component_register(
    SRCS "wifi_spi_bridge.c"
    INCLUDE_DIRS "." "../../common"
    REQUIRES esp_wifi esp_event esp_netif nvs_flash driver lwip
)
