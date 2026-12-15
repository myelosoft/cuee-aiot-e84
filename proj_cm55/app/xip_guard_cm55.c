/*******************************************************************************
 * xip_guard_cm55.c — CM55 half of the XIP guard (see shared/include/xip_guard.h)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 * Park loop adapted from the TESAIoT SDK xip_guard.c (Apache-2.0).
 ******************************************************************************/
#include "cy_pdl.h"
#include "xip_guard.h"

static bool              s_cyccnt_ok;
static uint32_t          s_abandoned;          /* token we timed out on */
static volatile uint32_t s_npu_busy;           /* set by the vision task */

void xip_guard_cm55_npu_busy(bool busy)
{
    s_npu_busy = busy ? 1U : 0U;
    __DMB();
}

/* The spin. It must not touch the flash being erased:
 *   .cy_itcm   code fetched from ITCM, not from QSPI
 *   noinline   so it is not folded back into the flash-resident caller
 *   O1         self-contained loop, no literal pool or library call
 * Interrupts are off: any ISR in the XIP window would fault on entry.
 * The NPU check happens with interrupts already off, so the vision task
 * cannot start an inference between the check and the park. */
CY_SECTION(".cy_itcm") __attribute__((noinline, optimize("O1")))
static int park(xip_guard_block_t *g, uint32_t token, uint32_t budget, bool use_cyccnt,
                volatile uint32_t *npu_busy)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (0U != *npu_busy) {                      /* NPU fetching weights: next tick */
        __set_PRIMASK(primask);
        return -1;
    }
    g->parked = token;
    __DMB();
    uint32_t start = DWT->CYCCNT;
    while (g->request == token) {
        if (use_cyccnt) {
            if ((uint32_t)(DWT->CYCCNT - start) >= budget) {
                break;
            }
        } else if (0U == budget--) {
            break;
        }
    }
    int timed_out = (g->request == token) ? 1 : 0;
    g->parked = 0U;
    g->parks++;
    __DMB();
    __set_PRIMASK(primask);
    return timed_out;
}

void xip_guard_cm55_poll(void)
{
    xip_guard_block_t *g = xip_guard_block();
    if (XIP_GUARD_MAGIC != g->magic) {
        return;
    }
    uint32_t token = g->request;
    if ((0U == token) || (token == s_abandoned)) {
        return;
    }
    /* cycles at 400 MHz: 8 s = 3.2e9, fits in 32 bits */
    uint32_t budget = (SystemCoreClock / 1000U) * XIP_GUARD_MAX_PARK_MS;
    if (1 == park(g, token, budget, s_cyccnt_ok, &s_npu_busy)) {
        s_abandoned = token;                    /* CM33 never let go: do not re-park */
    }
}

void xip_guard_cm55_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t c0 = DWT->CYCCNT;
    Cy_SysLib_DelayUs(10U);
    s_cyccnt_ok = (DWT->CYCCNT != c0);

    xip_guard_block_t *g = xip_guard_block();
    g->request = 0U;
    g->parked = 0U;
    g->parks = 0U;
    __DMB();
    g->magic = XIP_GUARD_MAGIC;                 /* published last */
    __DMB();
}
