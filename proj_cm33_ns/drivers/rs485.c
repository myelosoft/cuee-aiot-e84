/*******************************************************************************
 * rs485.c — the QWA309 base board's RS-485 port (SCB7 UART + RE/DE GPIOs)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "rs485.h"

#include <string.h>

#include "cybsp.h"
#include "cy_pdl.h"
#include "FreeRTOS.h"
#include "task.h"

#include "board_io.h"

#define RS_HW            (SCB7)
#define RS_PCLK          (PCLK_SCB7_CLOCK_SCB_EN)
#define RX_PORT          (GPIO_PRT13)
#define RX_PIN           (1U)
#define TX_PORT          (GPIO_PRT13)
#define TX_PIN           (2U)
#define RE_PORT          (GPIO_PRT17)      /* also SW6, camera RESET */
#define RE_PIN           (5U)
#define DE_PORT          (GPIO_PRT17)      /* also SW5, camera PWDN  */
#define DE_PIN           (7U)

/* Clock group 1 has no free 16-bit divider in the BSP; 16-bit #2 belongs to
 * CYBSP_GENERAL_PURPOSE_TIMER, which this firmware never starts, so the port
 * borrows it (an 8-bit divider cannot reach 9600 baud from 100 MHz). */
#define DIV_TYPE         (CY_SYSCLK_DIV_16_BIT)
#define DIV_NUM          (2U)
#define DIV_GRP          ((en_clk_dst_t)((1U << PERI_PCLK_GR_NUM_Pos) | (0U << PERI_PCLK_INST_NUM_Pos)))

static cy_stc_scb_uart_context_t s_ctx;
static bool     s_open;
static uint32_t s_baud_actual;
static uint32_t s_char_us = 1042U;

bool rs485_is_open(void)
{
    return s_open;
}

uint32_t rs485_actual_baud(void)
{
    return s_open ? s_baud_actual : 0U;
}

uint32_t rs485_char_us(void)
{
    return s_char_us;
}

static void pins_release(void)
{
    /* back to what board_io uses: pulled-up inputs (buttons / camera lines) */
    Cy_GPIO_Pin_FastInit(RE_PORT, RE_PIN, CY_GPIO_DM_PULLUP, 1U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(DE_PORT, DE_PIN, CY_GPIO_DM_PULLUP, 1U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(RX_PORT, RX_PIN, CY_GPIO_DM_HIGHZ, 1U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(TX_PORT, TX_PIN, CY_GPIO_DM_HIGHZ, 1U, HSIOM_SEL_GPIO);
}

const char *rs485_open(const rs485_cfg_t *cfg)
{
    if ((NULL == cfg) || (cfg->baud < 1200U) || (cfg->baud > 115200U) ||
        ((cfg->parity != 'N') && (cfg->parity != 'E') && (cfg->parity != 'O')) ||
        ((cfg->stop != 1U) && (cfg->stop != 2U))) {
        return "baud 1200..115200, parity N/E/O, stop 1/2";
    }
    if (board_cam_power_get()) {
        return "the camera is on: P17.5/P17.7 are its RESET/PWDN lines; stop Vision first";
    }
    rs485_close();

    /* pick the oversample (8..16) and divider closest to the baud rate */
    Cy_SysClk_PeriGroupSlaveInit(CY_MMIO_SCB7_PERI_NR, CY_MMIO_SCB7_GROUP_NR, CY_MMIO_SCB7_SLAVE_NR,
                                 CY_MMIO_SCB7_CLK_HF_NR);
    uint32_t src = Cy_SysClk_ClkHfGetFrequency(CY_MMIO_SCB7_CLK_HF_NR);
    if (0U == src) {
        src = 100000000UL;
    }
    uint32_t best_os = 16U, best_div = 1U, best_err = 0xFFFFFFFFUL;
    for (uint32_t os = 16U; os >= 8U; os--) {
        uint32_t div = (src + ((cfg->baud * os) / 2U)) / (cfg->baud * os);
        if ((div < 1U) || (div > 65536U)) {
            continue;
        }
        uint32_t got = src / (div * os);
        uint32_t err = (got > cfg->baud) ? (got - cfg->baud) : (cfg->baud - got);
        if (err < best_err) {
            best_err = err;
            best_os = os;
            best_div = div;
        }
    }
    if ((best_err * 50U) > cfg->baud) {                 /* > 2 % off */
        return "this baud rate cannot be made from the clock";
    }
    s_baud_actual = src / (best_div * best_os);
    uint32_t bits = 1U + 8U + ((cfg->parity != 'N') ? 1U : 0U) + cfg->stop;
    s_char_us = (bits * 1000000UL) / s_baud_actual;

    cy_stc_scb_uart_config_t c;
    memset(&c, 0, sizeof(c));
    c.uartMode = CY_SCB_UART_STANDARD;
    c.oversample = best_os;
    c.dataWidth = 8UL;
    c.parity = (cfg->parity == 'E') ? CY_SCB_UART_PARITY_EVEN :
               (cfg->parity == 'O') ? CY_SCB_UART_PARITY_ODD : CY_SCB_UART_PARITY_NONE;
    c.stopBits = (2U == cfg->stop) ? CY_SCB_UART_STOP_BITS_2 : CY_SCB_UART_STOP_BITS_1;
    c.enableInputFilter = true;
    c.breakWidth = 11UL;
    c.dropOnFrameError = true;
    c.dropOnParityError = true;
    c.rxFifoTriggerLevel = 1UL;
    c.txFifoTriggerLevel = 0UL;

    if (0U != (RS_HW->CTRL & SCB_CTRL_ENABLED_Msk)) {
        RS_HW->CTRL &= ~SCB_CTRL_ENABLED_Msk;
    }
    if (CY_SCB_UART_SUCCESS != Cy_SCB_UART_Init(RS_HW, &c, &s_ctx)) {
        return "UART init failed";
    }
    (void)Cy_SysClk_PeriPclkDisableDivider(DIV_GRP, DIV_TYPE, DIV_NUM);
    (void)Cy_SysClk_PeriPclkAssignDivider(RS_PCLK, DIV_TYPE, DIV_NUM);
    (void)Cy_SysClk_PeriPclkSetDivider(DIV_GRP, DIV_TYPE, DIV_NUM, best_div - 1U);
    (void)Cy_SysClk_PeriPclkEnableDivider(DIV_GRP, DIV_TYPE, DIV_NUM);

    /* listen always (RE low), talk only while sending (DE high) */
    Cy_GPIO_Pin_FastInit(DE_PORT, DE_PIN, CY_GPIO_DM_STRONG_IN_OFF, 0U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(RE_PORT, RE_PIN, CY_GPIO_DM_STRONG_IN_OFF, 0U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(RX_PORT, RX_PIN, CY_GPIO_DM_HIGHZ, 1U, P13_1_SCB7_UART_RX);
    Cy_GPIO_Pin_FastInit(TX_PORT, TX_PIN, CY_GPIO_DM_STRONG_IN_OFF, 1U, P13_2_SCB7_UART_TX);

    Cy_SCB_UART_Enable(RS_HW);
    Cy_SCB_UART_ClearRxFifo(RS_HW);
    s_open = true;
    board_rs485_claim(true);
    return NULL;
}

void rs485_close(void)
{
    if (s_open) {
        Cy_SCB_UART_Disable(RS_HW, &s_ctx);
        (void)Cy_SysClk_PeriPclkDisableDivider(DIV_GRP, DIV_TYPE, DIV_NUM);
    }
    s_open = false;
    pins_release();
    board_rs485_claim(false);
}

static uint32_t drain(uint8_t *buf, uint32_t have, uint32_t cap)
{
    uint32_t n = Cy_SCB_UART_GetNumInRxFifo(RS_HW);
    while (n-- > 0U) {
        uint32_t b = Cy_SCB_UART_Get(RS_HW);
        if (have < cap) {
            buf[have] = (uint8_t)b;
        }
        have++;
    }
    return have;
}

int rs485_xfer(const uint8_t *tx, size_t n, uint8_t *rx, size_t cap, size_t expect,
               uint32_t timeout_ms, bool *echo_ok)
{
    uint8_t echo[96];
    uint32_t got_echo = 0U;
    if (!s_open || (NULL == tx) || (0U == n) || (n > sizeof(echo))) {
        return -1;
    }
    Cy_SCB_UART_ClearRxFifo(RS_HW);
    Cy_SCB_UART_ClearRxFifoStatus(RS_HW, CY_SCB_UART_RX_INTR_MASK);

    /* talk */
    Cy_GPIO_Write(DE_PORT, DE_PIN, 1U);
    Cy_SysLib_DelayUs(20U);
    size_t sent = 0U;
    TickType_t t0 = xTaskGetTickCount();
    while (sent < n) {
        sent += Cy_SCB_UART_PutArray(RS_HW, (void *)(uintptr_t)&tx[sent], (uint32_t)(n - sent));
        got_echo = drain(echo, got_echo, sizeof(echo));
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(500)) {
            Cy_GPIO_Write(DE_PORT, DE_PIN, 0U);
            return -1;
        }
    }
    while (!Cy_SCB_UART_IsTxComplete(RS_HW)) {
        got_echo = drain(echo, got_echo, sizeof(echo));
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(500)) {
            Cy_GPIO_Write(DE_PORT, DE_PIN, 0U);
            return -1;
        }
    }
    Cy_GPIO_Write(DE_PORT, DE_PIN, 0U);                  /* listen again */

    /* the last echoed byte lands about now */
    Cy_SysLib_DelayUs(s_char_us / 2U);
    got_echo = drain(echo, got_echo, sizeof(echo));
    if (NULL != echo_ok) {
        *echo_ok = (got_echo == n) && (0 == memcmp(echo, tx, n));
    }

    /* the answer */
    uint32_t have = 0U;
    TickType_t start = xTaskGetTickCount();
    TickType_t last = start;
    uint32_t gap_us = (s_char_us * 7U) / 2U;
    gap_us = (gap_us < 1750U) ? 1750U : gap_us;          /* Modbus: >= 1.75 ms above 19200 */
    TickType_t gap = pdMS_TO_TICKS((gap_us + 999U) / 1000U) + 1U;
    for (;;) {
        uint32_t before = have;
        have = drain(rx, have, (uint32_t)cap);
        TickType_t now = xTaskGetTickCount();
        if (have != before) {
            last = now;
        }
        if ((0U != expect) && (have >= expect)) {
            break;
        }
        if ((have > 0U) && ((now - last) >= gap)) {
            break;                                       /* end of frame */
        }
        if ((0U == have) && ((now - start) >= pdMS_TO_TICKS(timeout_ms))) {
            break;
        }
        vTaskDelay(1);
    }
    return (int)((have > cap) ? cap : have);
}
