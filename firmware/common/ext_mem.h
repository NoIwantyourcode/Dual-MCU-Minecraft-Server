#pragma once
/*
 * External QSPI memory abstraction for Dual-MCU-Minecraft-Server:
 *   - U2 (MCU A) / U5 (MCU B): MT25QU NOR Flash   (PO0 CS, PP0..PP3 DQ0..DQ3)
 *   - U3 (MCU A) / U6 (MCU B): APS6404L PSRAM     (PN1 CE#, PN2..PN5 IO0..IO3)
 *
 * When CubeMX XSPI is enabled, define USE_EXTERNAL_XSPI=1 in CMake and provide
 * hxspi_flash / hxspi_psram handles. Without it, a safe internal SRAM fallback
 * keeps the firmware compiling and testable immediately.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EXT_FLASH_WORLD_OFFSET  0x00100000U /* Reserve first 1 MiB for FSBL/app */
#define EXT_FLASH_MAGIC         0x42494431U /* "BID1" bareiron delta snapshot */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t count;
    uint16_t entry_size;
    uint16_t crc16;
} ext_world_hdr_t;

bool ext_mem_init(void);

/* Persistent world-delta storage on MT25QU NOR Flash (U2 / U5) */
bool ext_mem_flash_save_deltas(const void *deltas, uint32_t count, uint16_t entry_size);
bool ext_mem_flash_load_deltas(void *deltas, uint32_t max_count, uint16_t entry_size, uint32_t *out_count);

/* Chunk / cache storage on APS6404L PSRAM (U3 / U6) */
bool ext_mem_psram_write(uint32_t offset, const void *src, uint32_t len);
bool ext_mem_psram_read(uint32_t offset, void *dst, uint32_t len);

#ifdef __cplusplus
}
#endif
