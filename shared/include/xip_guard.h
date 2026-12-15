/*******************************************************************************
 * xip_guard.h — keep CM55 off the QSPI flash while CM33 erases or programs it
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Design and handshake adapted from the TESAIoT SDK (ipc_xip_guard.h /
 * xip_guard.c, Apache-2.0, https://github.com/tesaiot/tesaiot-pse84-devkit-sdk),
 * which proved it on this board. Same block address, magic and timings, so
 * the reasoning in their file applies unchanged. Added here: the CM55 also
 * refuses to park while the Ethos-U55 NPU is running, because the NPU reads
 * model weights straight from this flash (TESAIoT's models run elsewhere).
 *
 * Why: CM55 executes in place from the S25HS512T that also holds the settings
 * volume. A 256 KB sector erase (typ. 0.8 s, max 5.9 s) or a page program
 * (~2 ms) makes the chip stop answering reads; the PDL only protects the core
 * that issues the command (interrupts off, SMIF driver in SRAM on CM33).
 *
 *   CM33                                  CM55 (UI tick, ~33 ms)
 *   request = T  ---------------------->  sees it, NPU idle?  park in ITCM,
 *   wait for parked == T <--------------  irq off, parked = T, spin
 *   erase / program                       (no instruction fetch from flash)
 *   request = 0  ---------------------->  leaves the spin, irq back on
 *
 * The block lives in CM55's shared SRAM region, which the CM55 MPU maps
 * non-cacheable (0x240FD000-0x240FFFFF), in its last 16 bytes. CM55's own
 * .cy_sharedmem ends near 0x240FF8E0 today: check the map if it grows.
 * If CM55 does not park, CM33 refuses the write (an error the caller can
 * retry) — an unguarded erase is a dead CM55 and a power cycle.
 ******************************************************************************/
#ifndef XIP_GUARD_H
#define XIP_GUARD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    volatile uint32_t magic;    /* XIP_GUARD_MAGIC once CM55 polls        */
    volatile uint32_t request;  /* CM33 -> CM55: park now (non-zero token)  */
    volatile uint32_t parked;   /* CM55 -> CM33: token it parked for        */
    volatile uint32_t parks;    /* completed parks (diagnostic)             */
} xip_guard_block_t;

#define XIP_GUARD_MAGIC         (0x58495047UL)  /* "XIPG" */
#define XIP_GUARD_ADDR          (0x240FFFF0UL)
#define XIP_GUARD_MAX_PARK_MS   (8000UL)        /* > worst-case sector erase */
#define XIP_GUARD_ACK_MS        (1500UL)        /* CM33 wait for the park    */
#define XIP_GUARD_MAGIC_WAIT_MS (15000UL)       /* CM33 wait for CM55 to poll */

static inline xip_guard_block_t *xip_guard_block(void)
{
    return (xip_guard_block_t *)XIP_GUARD_ADDR;
}

/* CM55 side (proj_cm55/app/xip_guard_cm55.c) */
void xip_guard_cm55_init(void);
void xip_guard_cm55_poll(void);        /* call between frames, from the UI tick */
void xip_guard_cm55_npu_busy(bool busy);

#endif /* XIP_GUARD_H */
