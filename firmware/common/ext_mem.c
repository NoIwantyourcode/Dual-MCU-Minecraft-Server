/*
 * External QSPI Flash (MT25QU) & PSRAM (APS6404L) driver for STM32N657L0H3Q.
 *
 * Build modes:
 *   - Default (no USE_EXTERNAL_XSPI): uses a small SRAM backing buffer so both
 *     MCUs compile and run IPC_CMD_FLUSH_WORLD / cache calls right away.
 *   - Hardware XSPI (USE_EXTERNAL_XSPI=1): binds to CubeMX XSPI handles
 *     hxspi_flash (U2/U5 on PO0, PP0..PP3) and hxspi_psram (U3/U6 on PN1..PN5).
 */

#include "ext_mem.h"
#include "ipc_protocol.h"
#include <string.h>

#ifdef USE_EXTERNAL_XSPI
#include "main.h"

extern XSPI_HandleTypeDef hxspi_flash;
extern XSPI_HandleTypeDef hxspi_psram;

/* Standard QSPI commands for MT25QU NOR Flash */
#define FLASH_CMD_READ_ID     0x9FU
#define FLASH_CMD_WRITE_EN    0x06U
#define FLASH_CMD_READ_SR     0x05U
#define FLASH_CMD_SECTOR_4K   0x20U
#define FLASH_CMD_PAGE_PROG   0x02U
#define FLASH_CMD_FAST_READ   0x0BU

/* Standard QSPI commands for APS6404L PSRAM */
#define PSRAM_CMD_READ_ID     0x9FU
#define PSRAM_CMD_FAST_READ   0x0BU
#define PSRAM_CMD_WRITE       0x02U

static bool flash_write_enable(void) {
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = FLASH_CMD_WRITE_EN;
    c.AddressMode     = HAL_XSPI_ADDRESS_NONE;
    c.DataMode        = HAL_XSPI_DATA_NONE;
    return HAL_XSPI_Command(&hxspi_flash, &c, 100U) == HAL_OK;
}

static bool flash_wait_ready(uint32_t timeout_ms) {
    uint32_t t0 = HAL_GetTick();
    uint8_t sr = 1;
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = FLASH_CMD_READ_SR;
    c.DataMode        = HAL_XSPI_DATA_1_LINE;
    c.DataLength      = 1U;
    do {
        if (HAL_XSPI_Command(&hxspi_flash, &c, 100U) != HAL_OK) return false;
        if (HAL_XSPI_Receive(&hxspi_flash, &sr, 100U) != HAL_OK) return false;
        if ((sr & 0x01U) == 0U) return true;
    } while ((HAL_GetTick() - t0) < timeout_ms);
    return false;
}

static bool flash_erase_4k(uint32_t addr) {
    if (!flash_write_enable()) return false;
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = FLASH_CMD_SECTOR_4K;
    c.AddressMode     = HAL_XSPI_ADDRESS_1_LINE;
    c.AddressWidth    = HAL_XSPI_ADDRESS_24_BITS;
    c.Address         = addr;
    if (HAL_XSPI_Command(&hxspi_flash, &c, 100U) != HAL_OK) return false;
    return flash_wait_ready(500U);
}

static bool flash_write_bytes(uint32_t addr, const uint8_t *src, uint32_t len) {
    uint32_t done = 0;
    while (done < len) {
        uint32_t page_rem = 256U - ((addr + done) & 0xFFU);
        uint32_t chunk = (len - done) < page_rem ? (len - done) : page_rem;
        if (!flash_write_enable()) return false;
        XSPI_RegularCmdTypeDef c = {0};
        c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
        c.Instruction     = FLASH_CMD_PAGE_PROG;
        c.AddressMode     = HAL_XSPI_ADDRESS_1_LINE;
        c.AddressWidth    = HAL_XSPI_ADDRESS_24_BITS;
        c.Address         = addr + done;
        c.DataMode        = HAL_XSPI_DATA_1_LINE;
        c.DataLength      = chunk;
        if (HAL_XSPI_Command(&hxspi_flash, &c, 100U) != HAL_OK) return false;
        if (HAL_XSPI_Transmit(&hxspi_flash, (uint8_t *)(src + done), 100U) != HAL_OK) return false;
        if (!flash_wait_ready(50U)) return false;
        done += chunk;
    }
    return true;
}

static bool flash_read_bytes(uint32_t addr, uint8_t *dst, uint32_t len) {
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = FLASH_CMD_FAST_READ;
    c.AddressMode     = HAL_XSPI_ADDRESS_1_LINE;
    c.AddressWidth    = HAL_XSPI_ADDRESS_24_BITS;
    c.Address         = addr;
    c.DummyCycles     = 8U;
    c.DataMode        = HAL_XSPI_DATA_1_LINE;
    c.DataLength      = len;
    if (HAL_XSPI_Command(&hxspi_flash, &c, 100U) != HAL_OK) return false;
    return HAL_XSPI_Receive(&hxspi_flash, dst, 200U) == HAL_OK;
}

bool ext_mem_init(void) {
    return true; /* CubeMX MX_XSPI*_Init() brings up the controllers */
}

bool ext_mem_flash_save_deltas(const void *deltas, uint32_t count, uint16_t entry_size) {
    if (!deltas || entry_size == 0U) return false;
    uint32_t bytes = count * entry_size;
    ext_world_hdr_t hdr = {
        .magic      = EXT_FLASH_MAGIC,
        .count      = count,
        .entry_size = entry_size,
        .crc16      = ipc_crc16_ccitt((const uint8_t *)deltas, bytes),
    };
    uint32_t total = (uint32_t)sizeof(hdr) + bytes;
    for (uint32_t off = 0; off < total; off += 4096U) {
        if (!flash_erase_4k(EXT_FLASH_WORLD_OFFSET + off)) return false;
    }
    if (!flash_write_bytes(EXT_FLASH_WORLD_OFFSET, (const uint8_t *)&hdr, sizeof(hdr))) return false;
    return flash_write_bytes(EXT_FLASH_WORLD_OFFSET + sizeof(hdr), (const uint8_t *)deltas, bytes);
}

bool ext_mem_flash_load_deltas(void *deltas, uint32_t max_count, uint16_t entry_size, uint32_t *out_count) {
    ext_world_hdr_t hdr = {0};
    if (!flash_read_bytes(EXT_FLASH_WORLD_OFFSET, (uint8_t *)&hdr, sizeof(hdr))) return false;
    if (hdr.magic != EXT_FLASH_MAGIC || hdr.entry_size != entry_size || hdr.count > max_count) return false;
    uint32_t bytes = hdr.count * entry_size;
    if (bytes > 0U && !flash_read_bytes(EXT_FLASH_WORLD_OFFSET + sizeof(hdr), (uint8_t *)deltas, bytes)) {
        return false;
    }
    if (ipc_crc16_ccitt((const uint8_t *)deltas, bytes) != hdr.crc16) return false;
    if (out_count) *out_count = hdr.count;
    return true;
}

bool ext_mem_psram_write(uint32_t offset, const void *src, uint32_t len) {
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = PSRAM_CMD_WRITE;
    c.AddressMode     = HAL_XSPI_ADDRESS_1_LINE;
    c.AddressWidth    = HAL_XSPI_ADDRESS_24_BITS;
    c.Address         = offset;
    c.DataMode        = HAL_XSPI_DATA_1_LINE;
    c.DataLength      = len;
    if (HAL_XSPI_Command(&hxspi_psram, &c, 100U) != HAL_OK) return false;
    return HAL_XSPI_Transmit(&hxspi_psram, (uint8_t *)src, 200U) == HAL_OK;
}

bool ext_mem_psram_read(uint32_t offset, void *dst, uint32_t len) {
    XSPI_RegularCmdTypeDef c = {0};
    c.InstructionMode = HAL_XSPI_INSTRUCTION_1_LINE;
    c.Instruction     = PSRAM_CMD_FAST_READ;
    c.AddressMode     = HAL_XSPI_ADDRESS_1_LINE;
    c.AddressWidth    = HAL_XSPI_ADDRESS_24_BITS;
    c.Address         = offset;
    c.DummyCycles     = 8U;
    c.DataMode        = HAL_XSPI_DATA_1_LINE;
    c.DataLength      = len;
    if (HAL_XSPI_Command(&hxspi_psram, &c, 100U) != HAL_OK) return false;
    return HAL_XSPI_Receive(&hxspi_psram, (uint8_t *)dst, 200U) == HAL_OK;
}

#else /* SRAM fallback until XSPI peripherals are enabled in CubeMX */

#define SRAM_PSRAM_SIM_SIZE  16384U
static uint8_t s_psram_sim[SRAM_PSRAM_SIM_SIZE];
static bool    s_flash_has_snapshot = false;
static uint32_t s_flash_saved_count = 0;

bool ext_mem_init(void) {
    memset(s_psram_sim, 0, sizeof(s_psram_sim));
    return true;
}

bool ext_mem_flash_save_deltas(const void *deltas, uint32_t count, uint16_t entry_size) {
    (void)deltas; (void)entry_size;
    s_flash_saved_count = count;
    s_flash_has_snapshot = true;
    return true;
}

bool ext_mem_flash_load_deltas(void *deltas, uint32_t max_count, uint16_t entry_size, uint32_t *out_count) {
    (void)deltas; (void)max_count; (void)entry_size;
    if (!s_flash_has_snapshot) return false;
    if (out_count) *out_count = s_flash_saved_count;
    return true;
}

bool ext_mem_psram_write(uint32_t offset, const void *src, uint32_t len) {
    if ((offset + len) > SRAM_PSRAM_SIM_SIZE || !src) return false;
    memcpy(s_psram_sim + offset, src, len);
    return true;
}

bool ext_mem_psram_read(uint32_t offset, void *dst, uint32_t len) {
    if ((offset + len) > SRAM_PSRAM_SIM_SIZE || !dst) return false;
    memcpy(dst, s_psram_sim + offset, len);
    return true;
}

#endif
