/*******************************************************************************
 * i2c_bus.c — 1.8 V sensor bus on SCB0 (P8.0 SCL / P8.1 SDA), 400 kHz
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "i2c_bus.h"

#include <string.h>
#include "cybsp.h"
#include "cy_scb_i2c.h"
#include "cy_sysint.h"
#include "cy_sysclk.h"
#include "FreeRTOS.h"
#include "semphr.h"

#define I2C_HW                  (CYBSP_I2C_CONTROLLER_HW)
#define I2C_IRQ                 (CYBSP_I2C_CONTROLLER_IRQ)
#define I2C_SCL_PORT            (GPIO_PRT8)
#define I2C_SCL_PIN             (0U)
#define I2C_SDA_PORT            (GPIO_PRT8)
#define I2C_SDA_PIN             (1U)
#define I2C_DATA_RATE_HZ        (400000UL)
#define I2C_XFER_TIMEOUT_US     (50000UL)
#define I2C_LOCK_TIMEOUT_MS     (200UL)
#define I2C_IRQ_PRIORITY        (7UL)

static cy_stc_scb_i2c_context_t s_ctx;
static SemaphoreHandle_t        s_lock;
static bool                     s_ready;

static void i2c_isr(void)
{
    Cy_SCB_I2C_MasterInterrupt(I2C_HW, &s_ctx);
}

/* Free a target that was interrupted mid-byte and still holds SDA low:
 * take the pins as GPIO, clock SCL nine times, then frame a STOP. Harmless
 * on an idle bus. */
static void bus_recover(void)
{
    I2C_HW->CTRL &= ~SCB_CTRL_ENABLED_Msk;

    Cy_GPIO_SetHSIOM(I2C_SCL_PORT, I2C_SCL_PIN, HSIOM_SEL_GPIO);
    Cy_GPIO_SetHSIOM(I2C_SDA_PORT, I2C_SDA_PIN, HSIOM_SEL_GPIO);
    Cy_GPIO_SetDrivemode(I2C_SCL_PORT, I2C_SCL_PIN, CY_GPIO_DM_OD_DRIVESLOW);
    Cy_GPIO_SetDrivemode(I2C_SDA_PORT, I2C_SDA_PIN, CY_GPIO_DM_OD_DRIVESLOW);
    Cy_GPIO_Set(I2C_SDA_PORT, I2C_SDA_PIN);
    Cy_GPIO_Set(I2C_SCL_PORT, I2C_SCL_PIN);
    Cy_SysLib_DelayUs(10U);

    for (uint32_t i = 0U; i < 9U; i++) {
        Cy_GPIO_Clr(I2C_SCL_PORT, I2C_SCL_PIN);
        Cy_SysLib_DelayUs(5U);
        Cy_GPIO_Set(I2C_SCL_PORT, I2C_SCL_PIN);
        Cy_SysLib_DelayUs(5U);
    }
    Cy_GPIO_Clr(I2C_SDA_PORT, I2C_SDA_PIN);
    Cy_SysLib_DelayUs(5U);
    Cy_GPIO_Set(I2C_SDA_PORT, I2C_SDA_PIN);
    Cy_SysLib_DelayUs(10U);
}

static bool hw_init(void)
{
    bus_recover();

    Cy_GPIO_SetHSIOM(I2C_SCL_PORT, I2C_SCL_PIN, P8_0_SCB0_I2C_SCL);
    Cy_GPIO_SetHSIOM(I2C_SDA_PORT, I2C_SDA_PIN, P8_1_SCB0_I2C_SDA);
    Cy_GPIO_SetDrivemode(I2C_SCL_PORT, I2C_SCL_PIN, CY_GPIO_DM_OD_DRIVESLOW);
    Cy_GPIO_SetDrivemode(I2C_SDA_PORT, I2C_SDA_PIN, CY_GPIO_DM_OD_DRIVESLOW);

    /* Cy_SCB_I2C_Init requires the block disabled. */
    if (0U != (I2C_HW->CTRL & SCB_CTRL_ENABLED_Msk)) {
        I2C_HW->CTRL &= ~SCB_CTRL_ENABLED_Msk;
    }

    if (CY_SCB_I2C_SUCCESS != Cy_SCB_I2C_Init(I2C_HW, &CYBSP_I2C_CONTROLLER_config, &s_ctx)) {
        return false;
    }

    Cy_SysClk_PeriPclkAssignDivider(PCLK_SCB0_CLOCK_SCB_EN,
                                    CYBSP_I2C_CONTROLLER_CLK_DIV_HW,
                                    CYBSP_I2C_CONTROLLER_CLK_DIV_NUM);
    Cy_SysClk_PeriPclkSetDivider((en_clk_dst_t)CYBSP_I2C_CONTROLLER_CLK_DIV_GRP_NUM,
                                 CYBSP_I2C_CONTROLLER_CLK_DIV_HW,
                                 CYBSP_I2C_CONTROLLER_CLK_DIV_NUM, 9U);
    Cy_SysClk_PeriPclkEnableDivider((en_clk_dst_t)CYBSP_I2C_CONTROLLER_CLK_DIV_GRP_NUM,
                                    CYBSP_I2C_CONTROLLER_CLK_DIV_HW,
                                    CYBSP_I2C_CONTROLLER_CLK_DIV_NUM);

    uint32_t clk_hz = Cy_SysClk_PeriPclkGetFrequency(PCLK_SCB0_CLOCK_SCB_EN,
                                                     CYBSP_I2C_CONTROLLER_CLK_DIV_HW,
                                                     CYBSP_I2C_CONTROLLER_CLK_DIV_NUM);
    if (0U == clk_hz) {
        clk_hz = 10000000UL;
    }
    (void)Cy_SCB_I2C_SetDataRate(I2C_HW, I2C_DATA_RATE_HZ, clk_hz);

    const cy_stc_sysint_t irq_cfg = {
        .intrSrc      = I2C_IRQ,
        .intrPriority = I2C_IRQ_PRIORITY,
    };
    (void)Cy_SysInt_Init(&irq_cfg, i2c_isr);
    NVIC_EnableIRQ(I2C_IRQ);

    Cy_SCB_I2C_Enable(I2C_HW);
    return true;
}

bool i2c_bus_init(void)
{
    if (s_ready) {
        return true;
    }
    if (NULL == s_lock) {
        s_lock = xSemaphoreCreateMutex();
        if (NULL == s_lock) {
            return false;
        }
    }
    s_ready = hw_init();
    return s_ready;
}

/* The driver context can believe a transfer is in flight while no interrupt
 * source is unmasked (observed on this board). Only a full re-init clears it. */
static void resync_if_stuck(void)
{
    uint32_t st = Cy_SCB_I2C_MasterGetStatus(I2C_HW, &s_ctx);
    if ((0U != (st & CY_SCB_I2C_MASTER_BUSY)) && (0U == I2C_HW->INTR_M_MASK)) {
        Cy_SCB_I2C_Disable(I2C_HW, &s_ctx);
        (void)hw_init();
    }
}

static bool wait_done(void)
{
    uint32_t t = I2C_XFER_TIMEOUT_US;
    while (0U != (CY_SCB_I2C_MASTER_BUSY & Cy_SCB_I2C_MasterGetStatus(I2C_HW, &s_ctx))) {
        Cy_SysLib_DelayUs(1U);
        if (0U == --t) {
            Cy_SCB_I2C_MasterAbortWrite(I2C_HW, &s_ctx);
            Cy_SCB_I2C_MasterAbortRead(I2C_HW, &s_ctx);
            return false;
        }
    }
    return (0U == (Cy_SCB_I2C_MasterGetStatus(I2C_HW, &s_ctx) & CY_SCB_I2C_MASTER_ERR));
}

static bool lock(void)
{
    if (!s_ready && !i2c_bus_init()) {
        return false;
    }
    return (pdTRUE == xSemaphoreTake(s_lock, pdMS_TO_TICKS(I2C_LOCK_TIMEOUT_MS)));
}

static void unlock(void)
{
    (void)xSemaphoreGive(s_lock);
}

static bool xfer_write(uint8_t addr, uint8_t *buf, uint32_t len, bool pending)
{
    cy_stc_scb_i2c_master_xfer_config_t x = {
        .slaveAddress = addr,
        .buffer       = buf,
        .bufferSize   = len,
        .xferPending  = pending,
    };
    if (CY_SCB_I2C_SUCCESS != Cy_SCB_I2C_MasterWrite(I2C_HW, &x, &s_ctx)) {
        return false;
    }
    return wait_done();
}

static bool xfer_read(uint8_t addr, uint8_t *buf, uint32_t len)
{
    cy_stc_scb_i2c_master_xfer_config_t x = {
        .slaveAddress = addr,
        .buffer       = buf,
        .bufferSize   = len,
        .xferPending  = false,
    };
    if (CY_SCB_I2C_SUCCESS != Cy_SCB_I2C_MasterRead(I2C_HW, &x, &s_ctx)) {
        return false;
    }
    return wait_done();
}

bool i2c_bus_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, uint16_t len)
{
    uint8_t buf[33];
    if (len > 32U) {
        return false;
    }
    buf[0] = reg;
    if ((NULL != data) && (len > 0U)) {
        memcpy(&buf[1], data, len);
    }
    if (!lock()) {
        return false;
    }
    resync_if_stuck();
    bool ok = xfer_write(addr, buf, (uint32_t)len + 1U, false);
    unlock();
    return ok;
}

bool i2c_bus_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint16_t len)
{
    if (!lock()) {
        return false;
    }
    resync_if_stuck();
    bool ok = xfer_write(addr, &reg, 1U, true) && xfer_read(addr, data, len);
    unlock();
    return ok;
}

bool i2c_bus_write_byte(uint8_t addr, uint8_t reg, uint8_t value)
{
    return i2c_bus_write_reg(addr, reg, &value, 1U);
}

bool i2c_bus_read_byte(uint8_t addr, uint8_t reg, uint8_t *value)
{
    return i2c_bus_read_reg(addr, reg, value, 1U);
}

bool i2c_bus_write_raw(uint8_t addr, const uint8_t *data, uint16_t len)
{
    if (!lock()) {
        return false;
    }
    resync_if_stuck();
    bool ok = xfer_write(addr, (uint8_t *)data, len, false);
    unlock();
    return ok;
}

bool i2c_bus_read_raw(uint8_t addr, uint8_t *data, uint16_t len)
{
    if (!lock()) {
        return false;
    }
    resync_if_stuck();
    bool ok = xfer_read(addr, data, len);
    unlock();
    return ok;
}

int i2c_bus_scan(uint8_t *found, int max_found)
{
    int n = 0;
    uint8_t dummy;
    for (uint8_t a = 0x08U; (a < 0x78U) && (n < max_found); a++) {
        if (i2c_bus_read_raw(a, &dummy, 1U)) {
            found[n++] = a;
        }
        Cy_SysLib_DelayUs(100U);
    }
    return n;
}
