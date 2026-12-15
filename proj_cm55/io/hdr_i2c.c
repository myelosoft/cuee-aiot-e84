/*******************************************************************************
 * hdr_i2c.c — byte-level transfers on the 3.3 V header bus (SCB5)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Uses the PDL's blocking low-level master API with a short per-byte timeout,
 * so a sick target costs a few milliseconds and never parks the GFX task.
 * GFX task only (see display.h).
 ******************************************************************************/
#include "hdr_i2c.h"
#include "display.h"

#define BYTE_TIMEOUT_MS   (3U)

bool hdr_i2c_write(uint8_t addr, const uint8_t *data, uint32_t len)
{
    cy_en_scb_i2c_status_t st = Cy_SCB_I2C_MasterSendStart(I2C3V3_HW, addr, CY_SCB_I2C_WRITE_XFER,
                                                           BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    for (uint32_t i = 0U; (CY_SCB_I2C_SUCCESS == st) && (i < len); i++) {
        st = Cy_SCB_I2C_MasterWriteByte(I2C3V3_HW, data[i], BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    }
    cy_en_scb_i2c_status_t sp = Cy_SCB_I2C_MasterSendStop(I2C3V3_HW, BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    return (CY_SCB_I2C_SUCCESS == st) && (CY_SCB_I2C_SUCCESS == sp);
}

bool hdr_i2c_read(uint8_t addr, uint8_t *data, uint32_t len)
{
    cy_en_scb_i2c_status_t st = Cy_SCB_I2C_MasterSendStart(I2C3V3_HW, addr, CY_SCB_I2C_READ_XFER,
                                                           BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    for (uint32_t i = 0U; (CY_SCB_I2C_SUCCESS == st) && (i < len); i++) {
        cy_en_scb_i2c_command_t ack = (i < (len - 1U)) ? CY_SCB_I2C_ACK : CY_SCB_I2C_NAK;
        st = Cy_SCB_I2C_MasterReadByte(I2C3V3_HW, ack, &data[i], BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    }
    cy_en_scb_i2c_status_t sp = Cy_SCB_I2C_MasterSendStop(I2C3V3_HW, BYTE_TIMEOUT_MS, &g_i2c3v3_ctx);
    return (CY_SCB_I2C_SUCCESS == st) && (CY_SCB_I2C_SUCCESS == sp);
}
