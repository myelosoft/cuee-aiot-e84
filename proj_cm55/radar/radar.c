/*******************************************************************************
 * radar.c — BGT60TR13C streaming + motion-based presence (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bring-up and FIFO handling follow Infineon's DEEPCRAFT radar deploy example
 * and its FreeRTOS port in the TESAIoT SDK (radar_task.c, Apache-2.0):
 *   - the sensor free-runs at 200 fps from one start_frame(); never re-trigger
 *   - drain every complete frame per cycle, restart the sequencer on FIFO
 *     error or when frames stop arriving for ~1 s
 *   - SPI waits are bounded (bgt60_platform_bounded.c) so a lost interrupt
 *     becomes an error return instead of a hang.
 ******************************************************************************/
#include "radar.h"

#include <string.h>
#include "cybsp.h"
#include "cy_scb_spi.h"
#include "cy_sysint.h"
#include "FreeRTOS.h"
#include "task.h"

#include "xensiv_bgt60trxx_mtb.h"
#include "xensiv_bgt60trxx_regs.h"
#include "radar_settings.h"
#include "ai_engine.h"

#define RADAR_TASK_STACK        (2048U)
#define RADAR_TASK_PRIO         (configMAX_PRIORITIES - 4)
#define SPI_IRQ_PRIORITY        (5U)
#define SAMPLES                 (P0_XENSIV_BGT60TRXX_CONF_NUM_SAMPLES_PER_CHIRP *  \
                                 P0_XENSIV_BGT60TRXX_CONF_NUM_CHIRPS_PER_FRAME *   \
                                 P0_XENSIV_BGT60TRXX_CONF_NUM_RX_ANTENNAS)
#define MAX_FRAMES_PER_CYCLE    (4U)
#define STALL_CYCLES            (200U)          /* x 5 ms = 1 s without frames */

#define PRESENCE_THRESHOLD      (20000.0f)      /* smoothed delta energy     */
#define PRESENCE_ON_FRAMES      (3U)
#define ABSENCE_OFF_FRAMES      (200U)          /* 1 s at 200 fps            */

static xensiv_bgt60trxx_mtb_t    s_dev;
static cy_stc_scb_spi_context_t  s_spi_ctx;
static uint16_t                  s_fifo[SAMPLES];

static volatile radar_state_t    s_state;
static int16_t                   s_chirp[SAMPLES];
static volatile uint32_t         s_chirp_seq;

static void spi_isr(void)
{
    Cy_SCB_SPI_Interrupt(CYBSP_SPI_CONTROLLER_HW, &s_spi_ctx);
}

static cy_rslt_t hw_init(void)
{
    if (CY_SCB_SPI_SUCCESS != Cy_SCB_SPI_Init(CYBSP_SPI_CONTROLLER_HW,
                                              &CYBSP_SPI_CONTROLLER_config, &s_spi_ctx)) {
        return CY_RSLT_TYPE_ERROR;
    }
    const cy_stc_sysint_t irq = {
        .intrSrc = CYBSP_SPI_CONTROLLER_IRQ, .intrPriority = SPI_IRQ_PRIORITY
    };
    (void)Cy_SysInt_Init(&irq, spi_isr);
    NVIC_EnableIRQ(CYBSP_SPI_CONTROLLER_IRQ);
    Cy_SCB_SPI_SetActiveSlaveSelect(CYBSP_SPI_CONTROLLER_HW, CY_SCB_SPI_SLAVE_SELECT1);
    Cy_SCB_SPI_Enable(CYBSP_SPI_CONTROLLER_HW);

    memset(&s_dev, 0, sizeof(s_dev));
    s_dev.iface.scb_inst = CYBSP_SPI_CONTROLLER_HW;
    s_dev.iface.spi      = &s_spi_ctx;
    s_dev.iface.sel_port = CYBSP_RSPI_CS_PORT;
    s_dev.iface.sel_pin  = CYBSP_RSPI_CS_PIN;
    s_dev.iface.rst_port = CYBSP_RADAR_RESET_PORT;
    s_dev.iface.rst_pin  = CYBSP_RADAR_RESET_PIN;
    s_dev.iface.irq_port = CYBSP_RADAR_INT_PORT;
    s_dev.iface.irq_pin  = CYBSP_RADAR_INT_PIN;
    s_dev.iface.irq_num  = CYBSP_RADAR_INT_IRQ;

    /* Gentler edges on the radar SPI lines (EMI) */
    Cy_GPIO_SetSlewRate(CYBSP_RSPI_MOSI_PORT, CYBSP_RSPI_MOSI_PIN, CY_GPIO_SLEW_FAST);
    Cy_GPIO_SetDriveSel(CYBSP_RSPI_MOSI_PORT, CYBSP_RSPI_MOSI_PIN, CY_GPIO_DRIVE_1_8);
    Cy_GPIO_SetSlewRate(CYBSP_RSPI_CLK_PORT, CYBSP_RSPI_CLK_PIN, CY_GPIO_SLEW_FAST);
    Cy_GPIO_SetDriveSel(CYBSP_RSPI_CLK_PORT, CYBSP_RSPI_CLK_PIN, CY_GPIO_DRIVE_1_8);

    cy_rslt_t r = xensiv_bgt60trxx_mtb_init(&s_dev, register_list_p0,
                                            P0_XENSIV_BGT60TRXX_CONF_NUM_REGS);
    if (CY_RSLT_SUCCESS != r) {
        return r;
    }
    vTaskDelay(pdMS_TO_TICKS(500));                          /* settle */
    (void)xensiv_bgt60trxx_set_fifo_limit(&s_dev.dev, SAMPLES);
    (void)xensiv_bgt60trxx_soft_reset(&s_dev.dev, XENSIV_BGT60TRXX_RESET_FIFO);
    return (XENSIV_BGT60TRXX_STATUS_OK == xensiv_bgt60trxx_start_frame(&s_dev.dev, true))
           ? CY_RSLT_SUCCESS : CY_RSLT_TYPE_ERROR;
}

static void restart_sequencer(void)
{
    (void)xensiv_bgt60trxx_start_frame(&s_dev.dev, false);
    (void)xensiv_bgt60trxx_soft_reset(&s_dev.dev, XENSIV_BGT60TRXX_RESET_FIFO);
    (void)xensiv_bgt60trxx_set_fifo_limit(&s_dev.dev, SAMPLES);
    (void)xensiv_bgt60trxx_start_frame(&s_dev.dev, true);
}

static void process_frame(const uint16_t *raw)
{
    static float prev = 0.0f, smooth = 0.0f;
    static uint32_t on = 0U, off = 0U;

    /* Mean square of the raw 12-bit samples. The absolute value is mostly
     * static clutter; presence comes from how much it changes frame to frame
     * (threshold tuned on this board by the TESAIoT SDK). */
    float e = 0.0f;
    for (uint32_t i = 0U; i < SAMPLES; i++) {
        float v = (float)raw[i];
        e += v * v;
        s_chirp[i] = (int16_t)raw[i];
    }
    e /= (float)SAMPLES;
    s_chirp_seq++;
    ai_feed_radar(raw, SAMPLES);                    /* range profile for the radar AI */

    float d = e - prev;
    prev = e;
    smooth = (0.1f * ((d < 0.0f) ? -d : d)) + (0.9f * smooth);

    bool pres = s_state.presence;
    if (smooth > PRESENCE_THRESHOLD) {
        off = 0U;
        if (++on >= PRESENCE_ON_FRAMES) {
            pres = true;
            on = PRESENCE_ON_FRAMES;
        }
    } else {
        on = 0U;
        if (++off >= ABSENCE_OFF_FRAMES) {
            pres = false;
            off = ABSENCE_OFF_FRAMES;
        }
    }
    s_state.energy   = e;
    s_state.motion   = smooth;
    s_state.presence = pres;
    s_state.frames++;
}

static void radar_task(void *arg)
{
    (void)arg;
    memset((void *)&s_state, 0, sizeof(s_state));

    if (CY_RSLT_SUCCESS != hw_init()) {
        for (;;) {                          /* keep the rest of the system alive */
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    s_state.ok = true;

    uint32_t last_frames = 0U, stall = 0U;
    for (;;) {
        uint32_t fstat = 0U;
        if (XENSIV_BGT60TRXX_STATUS_OK ==
            xensiv_bgt60trxx_get_reg(&s_dev.dev, XENSIV_BGT60TRXX_REG_FSTAT_TR13C, &fstat)) {
            if (0U != (fstat & (XENSIV_BGT60TRXX_REG_FSTAT_FOF_ERR_MSK |
                                XENSIV_BGT60TRXX_REG_FSTAT_FUF_ERR_MSK |
                                XENSIV_BGT60TRXX_REG_FSTAT_SPI_BURST_ERR_MSK |
                                XENSIV_BGT60TRXX_REG_FSTAT_CLK_NUM_ERR_MSK))) {
                restart_sequencer();
            } else if (0U == (fstat & XENSIV_BGT60TRXX_REG_FSTAT_EMPTY_MSK)) {
                uint32_t avail = (fstat & XENSIV_BGT60TRXX_REG_FSTAT_FILL_STATUS_MSK) * 2U;
                for (uint32_t n = 0U; (n < MAX_FRAMES_PER_CYCLE) && (avail >= SAMPLES); n++) {
                    if (XENSIV_BGT60TRXX_STATUS_OK !=
                        xensiv_bgt60trxx_get_fifo_data(&s_dev.dev, s_fifo, SAMPLES)) {
                        break;
                    }
                    process_frame(s_fifo);
                    avail -= SAMPLES;
                }
            }
        }

        if (s_state.frames != last_frames) {
            last_frames = s_state.frames;
            stall = 0U;
        } else if (++stall >= STALL_CYCLES) {
            restart_sequencer();
            stall = 0U;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

bool radar_start(void)
{
    return (pdPASS == xTaskCreate(radar_task, "radar", RADAR_TASK_STACK, NULL,
                                  RADAR_TASK_PRIO, NULL));
}

void radar_get(radar_state_t *out)
{
    out->ok       = s_state.ok;
    out->presence = s_state.presence;
    out->energy   = s_state.energy;
    out->motion   = s_state.motion;
    out->frames   = s_state.frames;
}

bool radar_latest_chirp(int16_t out[128], uint32_t *cursor)
{
    uint32_t seq = s_chirp_seq;
    if (seq == *cursor) {
        return false;
    }
    memcpy(out, s_chirp, sizeof(s_chirp));
    *cursor = seq;
    return true;
}
