/*******************************************************************************
 * console.c — printf() over the KitProg3 USB-UART (SCB2, 115200 8N1)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Only CM33_NS owns the debug UART; CM55 reports through shared memory.
 * No deep-sleep callback is registered because this firmware never enables
 * tickless deep sleep (no LPTimer is handed to abstraction-rtos).
 ******************************************************************************/
#include "console.h"

#include "cybsp.h"
#include "mtb_hal.h"
#include "cy_retarget_io.h"

static cy_stc_scb_uart_context_t s_uart_ctx;
static mtb_hal_uart_t            s_uart_hal;

bool console_init(void)
{
    if (CY_SCB_UART_SUCCESS != Cy_SCB_UART_Init(CYBSP_DEBUG_UART_HW, &CYBSP_DEBUG_UART_config,
                                                &s_uart_ctx)) {
        return false;
    }
    Cy_SCB_UART_Enable(CYBSP_DEBUG_UART_HW);
    if (CY_RSLT_SUCCESS != mtb_hal_uart_setup(&s_uart_hal, &CYBSP_DEBUG_UART_hal_config,
                                              &s_uart_ctx, NULL)) {
        return false;
    }
    return (CY_RSLT_SUCCESS == cy_retarget_io_init(&s_uart_hal));
}
