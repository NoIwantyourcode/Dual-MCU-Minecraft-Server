#pragma once
/*
 * Exact pinout for Dual-MCU-Minecraft-Server (DualMCUServer.kicad_sch / final.net)
 * Target MCUs:
 *   U1 (MCU A): STM32N657L0H3Q (223-VFBGA) - Network / bareiron host
 *   U4 (MCU B): STM32N657L0H3Q (223-VFBGA) - World / chunk worker
 *   U7 (Wi-Fi): ESP32-C6-MINI-1            - Wi-Fi 6 TCP:25565 <-> SPI bridge
 *
 * NOTE: Verify Alternate Function / GPIO init against your STM32CubeMX / HAL
 * configuration and STM32N657 datasheet (Rev matching your silicon).
 */

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 * 16-bit Inter-MCU Parallel Bus (U1 <-> U4, identical ball mapping on both)
 * Data lines span GPIOB, GPIOC, GPIOD, GPIOE (driven as bit-banded parallel
 * bus via BSRR/IDR rather than contiguous FMC pins).
 * -------------------------------------------------------------------------- */
#define BUS_D0_PORT   GPIOB
#define BUS_D0_PIN    (1U << 15)  /* Ball A14 */
#define BUS_D1_PORT   GPIOB
#define BUS_D1_PIN    (1U << 8)   /* Ball D15 */
#define BUS_D2_PORT   GPIOC
#define BUS_D2_PIN    (1U << 1)   /* Ball A7  */
#define BUS_D3_PORT   GPIOB
#define BUS_D3_PIN    (1U << 9)   /* Ball B15 */
#define BUS_D4_PORT   GPIOD
#define BUS_D4_PIN    (1U << 13)  /* Ball D16 */
#define BUS_D5_PORT   GPIOB
#define BUS_D5_PIN    (1U << 13)  /* Ball A16 */
#define BUS_D6_PORT   GPIOD
#define BUS_D6_PIN    (1U << 5)   /* Ball A15 */
#define BUS_D7_PORT   GPIOB
#define BUS_D7_PIN    (1U << 14)  /* Ball C17 */
#define BUS_D8_PORT   GPIOD
#define BUS_D8_PIN    (1U << 11)  /* Ball A17 */
#define BUS_D9_PORT   GPIOE
#define BUS_D9_PIN    (1U << 0)   /* Ball A18 */
#define BUS_D10_PORT  GPIOE
#define BUS_D10_PIN   (1U << 1)   /* Ball B18 */
#define BUS_D11_PORT  GPIOE
#define BUS_D11_PIN   (1U << 2)   /* Ball B19 */
#define BUS_D12_PORT  GPIOE
#define BUS_D12_PIN   (1U << 3)   /* Ball C18 */
#define BUS_D13_PORT  GPIOB
#define BUS_D13_PIN   (1U << 0)   /* Ball C19 */
#define BUS_D14_PORT  GPIOB
#define BUS_D14_PIN   (1U << 6)   /* Ball D19 */
#define BUS_D15_PORT  GPIOB
#define BUS_D15_PIN   (1U << 7)   /* Ball E16 */

/* Bus Control & Handshake Lines (U1 <-> U4) */
#define BUS_NE1_CS_PORT   GPIOD
#define BUS_NE1_CS_PIN    (1U << 7)  /* Ball F11 - active low chip select */
#define BUS_NOE_PORT      GPIOD
#define BUS_NOE_PIN       (1U << 4)  /* Ball B13 - active low output enable */
#define BUS_NWE_PORT      GPIOD
#define BUS_NWE_PIN       (1U << 1)  /* Ball D12 - active low write strobe */
#define BUS_IRQ_A2B_PORT  GPIOA
#define BUS_IRQ_A2B_PIN   (1U << 8)  /* Ball T9  - A->B frame ready */
#define BUS_IRQ_B2A_PORT  GPIOA
#define BUS_IRQ_B2A_PIN   (1U << 9)  /* Ball V9  - B->A frame ready */

/* --------------------------------------------------------------------------
 * U1 (MCU A) <-> U7 (ESP32-C6-MINI-1) SPI1 + Control Bridge
 * -------------------------------------------------------------------------- */
#define ESP_SPI_CLK_PORT    GPIOA
#define ESP_SPI_CLK_PIN     (1U << 5)  /* U1.V10 -> U7.15 (IO6)  */
#define ESP_SPI_MISO_PORT   GPIOA
#define ESP_SPI_MISO_PIN    (1U << 6)  /* U1.T10 -> U7.5  (IO2)  */
#define ESP_SPI_MOSI_PORT   GPIOA
#define ESP_SPI_MOSI_PIN    (1U << 7)  /* U1.V15 -> U7.16 (IO7)  */
#define ESP_SPI_CS_PORT     GPIOA
#define ESP_SPI_CS_PIN      (1U << 4)  /* U1.W17 -> U7.24 (IO18) */
#define ESP_HANDSHAKE_PORT  GPIOA
#define ESP_HANDSHAKE_PIN   (1U << 0)  /* U1.V12 -> U7.6  (IO3)  */
#define ESP_DATA_REQ_PORT   GPIOA
#define ESP_DATA_REQ_PIN    (1U << 1)  /* U1.W12 -> U7.9  (IO4)  */
#define ESP_EN_PORT         GPIOA
#define ESP_EN_PIN          (1U << 2)  /* U1.W10 -> U7.8  (EN)   */

/* ESP32-C6 GPIO numbers (for ESP-IDF firmware) */
#define C6_GPIO_SPI_CLK     6
#define C6_GPIO_SPI_MOSI    7
#define C6_GPIO_SPI_MISO    2
#define C6_GPIO_SPI_CS      18
#define C6_GPIO_HANDSHAKE   3
#define C6_GPIO_DATA_REQ    4
#define C6_GPIO_BOOT_BTN    9

/* --------------------------------------------------------------------------
 * QSPI NOR Flash (U2 on MCU A, U5 on MCU B) & PSRAM (U3 on MCU A, U6 on MCU B)
 * -------------------------------------------------------------------------- */
/* Flash (XSPI/OCTOSPI): CS=PO0(F16), DQ0=PP0(H18), DQ1=PP1(F18), DQ2=PP2(K18), DQ3=PP3(K19) */
/* PSRAM (XSPI/OCTOSPI): CE#=PN1(P16), IO0=PN2(T19), IO1=PN3(P19), IO2=PN4(V19), IO3=PN5(U18) */

#ifdef __cplusplus
}
#endif
