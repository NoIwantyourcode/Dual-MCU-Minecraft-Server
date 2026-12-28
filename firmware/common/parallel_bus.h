#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ipc_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUS_ROLE_MCU_A = 0, /* drives NE1_CS, NWE, NOE, IRQ_A2B; samples IRQ_B2A */
    BUS_ROLE_MCU_B = 1, /* samples NE1_CS, NWE, NOE, IRQ_A2B; drives IRQ_B2A */
} bus_role_t;

void parallel_bus_init(bus_role_t role);

/* Raw word-level helpers matching the exact U1 <-> U4 ball map */
void     parallel_bus_set_dir_output(void);
void     parallel_bus_set_dir_input(void);
void     parallel_bus_write_word(uint16_t word);
uint16_t parallel_bus_read_word(void);

/* Framed packet send/receive with CRC-16 and IRQ handshake */
bool parallel_bus_send_frame(bus_role_t role, uint16_t cmd, uint16_t seq,
                             const void *payload, uint16_t payload_len,
                             uint32_t timeout_ms);

bool parallel_bus_recv_frame(bus_role_t role, ipc_hdr_t *out_hdr,
                             void *payload_buf, uint16_t max_payload_len,
                             uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
