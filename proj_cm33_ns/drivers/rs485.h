/*******************************************************************************
 * rs485.h — the QWA309 base board's RS-485 port (ISL3178, half duplex)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 *   RO -> P13.1 (SCB7 UART RX)    DI <- P13.2 (SCB7 UART TX)   always wired
 *   RE <- P17.5 (low = listen)    DE <- P17.7 (high = talk)    only with SW14 ON
 *
 * P17.5 / P17.7 are also the SW6 / SW5 buttons and the camera's RESET / PWDN
 * lines, so while the port is open the camera cannot run and the two buttons
 * read as released (rs485_open refuses while the camera is powered).
 * The receiver stays on while we transmit, so every frame comes back as an
 * echo: that proves SW14 is ON and the transceiver is alive.
 ******************************************************************************/
#ifndef RS485_H
#define RS485_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t baud;          /* 1200 .. 115200                */
    char     parity;        /* 'N', 'E', 'O'                 */
    uint8_t  stop;          /* 1 or 2                        */
} rs485_cfg_t;

/* NULL if fine, else why not. */
const char *rs485_open(const rs485_cfg_t *cfg);
void rs485_close(void);
bool rs485_is_open(void);
uint32_t rs485_actual_baud(void);          /* what the divider really gives */

/* Send n bytes, then collect the answer into rx: stops at `expect` bytes
 * (0 = unknown), at a silence of 3.5 characters after the first byte, or at
 * timeout_ms with nothing. Returns bytes received, -1 on a send problem.
 * *echo_ok tells whether our own frame came back (SW14 ON). */
int rs485_xfer(const uint8_t *tx, size_t n, uint8_t *rx, size_t cap, size_t expect,
               uint32_t timeout_ms, bool *echo_ok);

/* Microseconds per character at the current setting (for timing rules) */
uint32_t rs485_char_us(void);

#endif /* RS485_H */
