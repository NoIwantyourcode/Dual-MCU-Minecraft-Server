/*
 * 16-bit parallel inter-MCU bus driver for Dual-MCU-Minecraft-Server
 * Uses exact pinout from board_pins.h (GPIOB/C/D/E scattered D0..D15 balls).
 *
 * Replace stm32n6xx_hal.h include / HAL_GetTick() with your active SDK header
 * if building with bare-metal CMSIS instead of STM32CubeN6 HAL.
 */

#include "parallel_bus.h"
#include "board_pins.h"
#include "stm32n6xx_hal.h"

typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;
} bus_pin_t;

static const bus_pin_t k_data_pins[16] = {
    { BUS_D0_PORT,  BUS_D0_PIN  },
    { BUS_D1_PORT,  BUS_D1_PIN  },
    { BUS_D2_PORT,  BUS_D2_PIN  },
    { BUS_D3_PORT,  BUS_D3_PIN  },
    { BUS_D4_PORT,  BUS_D4_PIN  },
    { BUS_D5_PORT,  BUS_D5_PIN  },
    { BUS_D6_PORT,  BUS_D6_PIN  },
    { BUS_D7_PORT,  BUS_D7_PIN  },
    { BUS_D8_PORT,  BUS_D8_PIN  },
    { BUS_D9_PORT,  BUS_D9_PIN  },
    { BUS_D10_PORT, BUS_D10_PIN },
    { BUS_D11_PORT, BUS_D11_PIN },
    { BUS_D12_PORT, BUS_D12_PIN },
    { BUS_D13_PORT, BUS_D13_PIN },
    { BUS_D14_PORT, BUS_D14_PIN },
    { BUS_D15_PORT, BUS_D15_PIN },
};

static inline void bus_delay_ns(void) {
    /* ~30 ns strobe hold at 600-800 MHz STM32N6 core clock */
    for (volatile int i = 0; i < 8; i++) {
        __NOP();
    }
}

void parallel_bus_set_dir_output(void) {
    GPIO_InitTypeDef g = {0};
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    for (int i = 0; i < 16; i++) {
        g.Pin = k_data_pins[i].pin;
        HAL_GPIO_Init(k_data_pins[i].port, &g);
    }
}

void parallel_bus_set_dir_input(void) {
    GPIO_InitTypeDef g = {0};
    g.Mode  = GPIO_MODE_INPUT;
    g.Pull  = GPIO_PULLDOWN;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    for (int i = 0; i < 16; i++) {
        g.Pin = k_data_pins[i].pin;
        HAL_GPIO_Init(k_data_pins[i].port, &g);
    }
}

void parallel_bus_init(bus_role_t role) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    parallel_bus_set_dir_input();

    GPIO_InitTypeDef g = {0};
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Pull  = GPIO_NOPULL;

    if (role == BUS_ROLE_MCU_A) {
        /* MCU A drives CS/NOE/NWE (idle high) and IRQ_A2B (idle low) */
        g.Mode = GPIO_MODE_OUTPUT_PP;
        g.Pin = BUS_NE1_CS_PIN | BUS_NOE_PIN | BUS_NWE_PIN;
        HAL_GPIO_Init(GPIOD, &g);
        HAL_GPIO_WritePin(GPIOD, BUS_NE1_CS_PIN | BUS_NOE_PIN | BUS_NWE_PIN, GPIO_PIN_SET);

        g.Pin = BUS_IRQ_A2B_PIN;
        HAL_GPIO_Init(BUS_IRQ_A2B_PORT, &g);
        HAL_GPIO_WritePin(BUS_IRQ_A2B_PORT, BUS_IRQ_A2B_PIN, GPIO_PIN_RESET);

        g.Mode = GPIO_MODE_INPUT;
        g.Pull = GPIO_PULLDOWN;
        g.Pin  = BUS_IRQ_B2A_PIN;
        HAL_GPIO_Init(BUS_IRQ_B2A_PORT, &g);
    } else {
        /* MCU B samples CS/NOE/NWE and IRQ_A2B; drives IRQ_B2A (idle low) */
        g.Mode = GPIO_MODE_INPUT;
        g.Pull = GPIO_PULLUP;
        g.Pin  = BUS_NE1_CS_PIN | BUS_NOE_PIN | BUS_NWE_PIN;
        HAL_GPIO_Init(GPIOD, &g);

        g.Pull = GPIO_PULLDOWN;
        g.Pin  = BUS_IRQ_A2B_PIN;
        HAL_GPIO_Init(BUS_IRQ_A2B_PORT, &g);

        g.Mode = GPIO_MODE_OUTPUT_PP;
        g.Pull = GPIO_NOPULL;
        g.Pin  = BUS_IRQ_B2A_PIN;
        HAL_GPIO_Init(BUS_IRQ_B2A_PORT, &g);
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_RESET);
    }
}

void parallel_bus_write_word(uint16_t word) {
    /* Fast atomic BSRR set/reset per port */
    uint32_t b_set = 0, b_rst = 0;
    uint32_t c_set = 0, c_rst = 0;
    uint32_t d_set = 0, d_rst = 0;
    uint32_t e_set = 0, e_rst = 0;

    for (int i = 0; i < 16; i++) {
        uint16_t pin = k_data_pins[i].pin;
        int high = (word >> i) & 1U;
        if (k_data_pins[i].port == GPIOB) { if (high) b_set |= pin; else b_rst |= pin; }
        else if (k_data_pins[i].port == GPIOC) { if (high) c_set |= pin; else c_rst |= pin; }
        else if (k_data_pins[i].port == GPIOD) { if (high) d_set |= pin; else d_rst |= pin; }
        else if (k_data_pins[i].port == GPIOE) { if (high) e_set |= pin; else e_rst |= pin; }
    }

    GPIOB->BSRR = b_set | (b_rst << 16);
    GPIOC->BSRR = c_set | (c_rst << 16);
    GPIOD->BSRR = d_set | (d_rst << 16);
    GPIOE->BSRR = e_set | (e_rst << 16);
}

uint16_t parallel_bus_read_word(void) {
    uint32_t pb = GPIOB->IDR;
    uint32_t pc = GPIOC->IDR;
    uint32_t pd = GPIOD->IDR;
    uint32_t pe = GPIOE->IDR;
    uint16_t w = 0;

    for (int i = 0; i < 16; i++) {
        uint32_t reg = 0;
        if (k_data_pins[i].port == GPIOB) reg = pb;
        else if (k_data_pins[i].port == GPIOC) reg = pc;
        else if (k_data_pins[i].port == GPIOD) reg = pd;
        else if (k_data_pins[i].port == GPIOE) reg = pe;
        if (reg & k_data_pins[i].pin) {
            w |= (uint16_t)(1U << i);
        }
    }
    return w;
}

static bool wait_pin_state(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState wanted, uint32_t deadline_ms) {
    while (HAL_GPIO_ReadPin(port, pin) != wanted) {
        if ((int32_t)(HAL_GetTick() - deadline_ms) >= 0) {
            return false;
        }
    }
    return true;
}

static void write_words_master(const uint16_t *words, uint32_t count) {
    parallel_bus_set_dir_output();
    BUS_NE1_CS_PORT->BSRR = ((uint32_t)BUS_NE1_CS_PIN << 16); /* CS low */
    for (uint32_t i = 0; i < count; i++) {
        parallel_bus_write_word(words[i]);
        BUS_NWE_PORT->BSRR = ((uint32_t)BUS_NWE_PIN << 16); /* NWE low */
        bus_delay_ns();
        BUS_NWE_PORT->BSRR = BUS_NWE_PIN;                   /* NWE high */
        bus_delay_ns();
    }
    BUS_NE1_CS_PORT->BSRR = BUS_NE1_CS_PIN; /* CS high */
    parallel_bus_set_dir_input();
}

static void read_words_master(uint16_t *words, uint32_t count) {
    parallel_bus_set_dir_input();
    BUS_NE1_CS_PORT->BSRR = ((uint32_t)BUS_NE1_CS_PIN << 16); /* CS low */
    for (uint32_t i = 0; i < count; i++) {
        BUS_NOE_PORT->BSRR = ((uint32_t)BUS_NOE_PIN << 16); /* NOE low */
        bus_delay_ns();
        words[i] = parallel_bus_read_word();
        BUS_NOE_PORT->BSRR = BUS_NOE_PIN;                   /* NOE high */
        bus_delay_ns();
    }
    BUS_NE1_CS_PORT->BSRR = BUS_NE1_CS_PIN; /* CS high */
}

bool parallel_bus_send_frame(bus_role_t role, uint16_t cmd, uint16_t seq,
                             const void *payload, uint16_t payload_len,
                             uint32_t timeout_ms) {
    if (payload_len > IPC_MAX_PAYLOAD) {
        return false;
    }

    ipc_hdr_t hdr = {
        .magic       = IPC_MAGIC,
        .cmd         = cmd,
        .seq         = seq,
        .payload_len = payload_len,
        .crc16       = payload_len ? ipc_crc16_ccitt((const uint8_t *)payload, payload_len) : 0xFFFFU,
    };

    const uint32_t hdr_words = sizeof(hdr) / 2U;
    const uint32_t pay_words = (payload_len + 1U) / 2U;
    const uint32_t deadline  = HAL_GetTick() + timeout_ms;

    if (role == BUS_ROLE_MCU_A) {
        /* Pulse IRQ_A2B high so MCU B enters slave receive */
        HAL_GPIO_WritePin(BUS_IRQ_A2B_PORT, BUS_IRQ_A2B_PIN, GPIO_PIN_SET);
        if (!wait_pin_state(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_SET, deadline)) {
            HAL_GPIO_WritePin(BUS_IRQ_A2B_PORT, BUS_IRQ_A2B_PIN, GPIO_PIN_RESET);
            return false;
        }
        write_words_master((const uint16_t *)&hdr, hdr_words);
        if (pay_words > 0) {
            write_words_master((const uint16_t *)payload, pay_words);
        }
        HAL_GPIO_WritePin(BUS_IRQ_A2B_PORT, BUS_IRQ_A2B_PIN, GPIO_PIN_RESET);
        return true;
    } else {
        /* MCU B slave reply: signal IRQ_B2A high, wait for MCU A to clock NOE */
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_SET);
        parallel_bus_set_dir_output();

        const uint16_t *hw = (const uint16_t *)&hdr;
        for (uint32_t i = 0; i < hdr_words; i++) {
            parallel_bus_write_word(hw[i]);
            if (!wait_pin_state(BUS_NOE_PORT, BUS_NOE_PIN, GPIO_PIN_RESET, deadline)) goto fail;
            if (!wait_pin_state(BUS_NOE_PORT, BUS_NOE_PIN, GPIO_PIN_SET, deadline))   goto fail;
        }
        const uint16_t *pw = (const uint16_t *)payload;
        for (uint32_t i = 0; i < pay_words; i++) {
            parallel_bus_write_word(pw[i]);
            if (!wait_pin_state(BUS_NOE_PORT, BUS_NOE_PIN, GPIO_PIN_RESET, deadline)) goto fail;
            if (!wait_pin_state(BUS_NOE_PORT, BUS_NOE_PIN, GPIO_PIN_SET, deadline))   goto fail;
        }

        parallel_bus_set_dir_input();
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_RESET);
        return true;
    fail:
        parallel_bus_set_dir_input();
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_RESET);
        return false;
    }
}

bool parallel_bus_recv_frame(bus_role_t role, ipc_hdr_t *out_hdr,
                             void *payload_buf, uint16_t max_payload_len,
                             uint32_t timeout_ms) {
    const uint32_t hdr_words = sizeof(ipc_hdr_t) / 2U;
    const uint32_t deadline  = HAL_GetTick() + timeout_ms;

    if (role == BUS_ROLE_MCU_A) {
        if (!wait_pin_state(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_SET, deadline)) {
            return false;
        }
        read_words_master((uint16_t *)out_hdr, hdr_words);
        if (out_hdr->magic != IPC_MAGIC || out_hdr->payload_len > max_payload_len) {
            return false;
        }
        uint32_t pay_words = (out_hdr->payload_len + 1U) / 2U;
        if (pay_words > 0) {
            read_words_master((uint16_t *)payload_buf, pay_words);
        }
    } else {
        /* MCU B waits for IRQ_A2B, asserts IRQ_B2A as ready ack, clocks on NWE */
        if (!wait_pin_state(BUS_IRQ_A2B_PORT, BUS_IRQ_A2B_PIN, GPIO_PIN_SET, deadline)) {
            return false;
        }
        parallel_bus_set_dir_input();
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_SET);

        uint16_t *hw = (uint16_t *)out_hdr;
        for (uint32_t i = 0; i < hdr_words; i++) {
            if (!wait_pin_state(BUS_NWE_PORT, BUS_NWE_PIN, GPIO_PIN_RESET, deadline)) goto fail_b;
            hw[i] = parallel_bus_read_word();
            if (!wait_pin_state(BUS_NWE_PORT, BUS_NWE_PIN, GPIO_PIN_SET, deadline))   goto fail_b;
        }
        if (out_hdr->magic != IPC_MAGIC || out_hdr->payload_len > max_payload_len) {
            goto fail_b;
        }
        uint32_t pay_words = (out_hdr->payload_len + 1U) / 2U;
        uint16_t *pw = (uint16_t *)payload_buf;
        for (uint32_t i = 0; i < pay_words; i++) {
            if (!wait_pin_state(BUS_NWE_PORT, BUS_NWE_PIN, GPIO_PIN_RESET, deadline)) goto fail_b;
            pw[i] = parallel_bus_read_word();
            if (!wait_pin_state(BUS_NWE_PORT, BUS_NWE_PIN, GPIO_PIN_SET, deadline))   goto fail_b;
        }
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_RESET);
        goto check_crc;
    fail_b:
        HAL_GPIO_WritePin(BUS_IRQ_B2A_PORT, BUS_IRQ_B2A_PIN, GPIO_PIN_RESET);
        return false;
    }

check_crc:
    if (out_hdr->payload_len > 0) {
        uint16_t calc = ipc_crc16_ccitt((const uint8_t *)payload_buf, out_hdr->payload_len);
        if (calc != out_hdr->crc16) {
            return false;
        }
    }
    return true;
}
