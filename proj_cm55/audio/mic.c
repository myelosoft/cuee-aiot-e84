/*******************************************************************************
 * mic.c — PDM microphone level meter (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * PDM set-up follows the BSP's design.modus (CYBSP_PDM_config, channel 3) as
 * used by Infineon's audio examples and the TESAIoT SDK audio_pdm.c.
 ******************************************************************************/
#include "mic.h"

#include <math.h>
#include <string.h>
#include "cybsp.h"
#include "cy_pdl.h"
#include "FreeRTOS.h"
#include "task.h"
#include "ai_engine.h"

#define PDM_CHANNEL         (3U)
#define PDM_IRQ_PRIORITY    (2U)
#define HW_FIFO_TRIG        (32U)                       /* half of the 64-deep FIFO */
#define IRQS_PER_FRAME      (MIC_FRAME_SAMPLES / HW_FIFO_TRIG)
#define MIC_TASK_STACK      (1024U)
#define MIC_TASK_PRIO       (tskIDLE_PRIORITY + 2U)

static int16_t           s_buf[2][MIC_FRAME_SAMPLES];
static volatile uint8_t  s_active;                      /* buffer the ISR fills */
static volatile bool     s_full;
static volatile uint32_t s_frame_seq;
static int16_t           s_work[MIC_FRAME_SAMPLES];
static volatile float    s_db = -90.0f, s_pk = -90.0f;
static bool              s_ok;

static void pdm_isr(void)
{
    static uint32_t n = 0U;
    uint32_t st = Cy_PDM_PCM_Channel_GetInterruptStatusMasked(CYBSP_PDM_HW, PDM_CHANNEL);

    if (0U != (CY_PDM_PCM_INTR_RX_TRIGGER & st)) {
        int16_t *dst = &s_buf[s_active][n * HW_FIFO_TRIG];
        for (uint32_t i = 0U; i < HW_FIFO_TRIG; i++) {
            dst[i] = (int16_t)Cy_PDM_PCM_Channel_ReadFifo(CYBSP_PDM_HW, PDM_CHANNEL);
        }
        Cy_PDM_PCM_Channel_ClearInterrupt(CYBSP_PDM_HW, PDM_CHANNEL, CY_PDM_PCM_INTR_RX_TRIGGER);
        if (++n >= IRQS_PER_FRAME) {
            n = 0U;
            s_active ^= 1U;
            s_full = true;
            s_frame_seq++;
        }
    }
    if (0U != ((CY_PDM_PCM_INTR_RX_FIR_OVERFLOW | CY_PDM_PCM_INTR_RX_OVERFLOW |
                CY_PDM_PCM_INTR_RX_IF_OVERFLOW | CY_PDM_PCM_INTR_RX_UNDERFLOW) & st)) {
        Cy_PDM_PCM_Channel_ClearInterrupt(CYBSP_PDM_HW, PDM_CHANNEL, CY_PDM_PCM_INTR_MASK);
    }
}

static bool pdm_init(void)
{
    if (CY_PDM_PCM_SUCCESS != Cy_PDM_PCM_Init(CYBSP_PDM_HW, &CYBSP_PDM_config)) {
        return false;
    }
    Cy_PDM_PCM_Channel_Enable(CYBSP_PDM_HW, PDM_CHANNEL);
    (void)Cy_PDM_PCM_Channel_Init(CYBSP_PDM_HW, &channel_3_config, (uint8_t)PDM_CHANNEL);
    Cy_PDM_PCM_SetGain(CYBSP_PDM_HW, PDM_CHANNEL, CY_PDM_PCM_SEL_GAIN_5DB);
    Cy_PDM_PCM_Channel_ClearInterrupt(CYBSP_PDM_HW, PDM_CHANNEL, CY_PDM_PCM_INTR_MASK);
    Cy_PDM_PCM_Channel_SetInterruptMask(CYBSP_PDM_HW, PDM_CHANNEL, CY_PDM_PCM_INTR_MASK);

    const cy_stc_sysint_t irq = {
        .intrSrc = (IRQn_Type)CYBSP_PDM_CHANNEL_3_IRQ, .intrPriority = PDM_IRQ_PRIORITY
    };
    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&irq, pdm_isr)) {
        return false;
    }
    NVIC_ClearPendingIRQ(irq.intrSrc);
    NVIC_EnableIRQ(irq.intrSrc);
    Cy_PDM_PCM_Activate_Channel(CYBSP_PDM_HW, PDM_CHANNEL);
    return true;
}

static bool grab_frame(int16_t *out)
{
    if (!s_full) {
        return false;
    }
    uint32_t irq = Cy_SysLib_EnterCriticalSection();
    s_full = false;
    memcpy(out, s_buf[s_active ^ 1U], sizeof(s_buf[0]));
    Cy_SysLib_ExitCriticalSection(irq);
    return true;
}

static void mic_task(void *arg)
{
    (void)arg;
    float peak_hold = -90.0f;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (!grab_frame(s_work)) {
            continue;
        }
        ai_feed_audio(s_work, MIC_FRAME_SAMPLES);        /* sound AI window */
        float mean = 0.0f;
        for (uint32_t i = 0U; i < MIC_FRAME_SAMPLES; i++) {
            mean += (float)s_work[i];
        }
        mean /= (float)MIC_FRAME_SAMPLES;
        float acc = 0.0f, pk = 0.0f;
        for (uint32_t i = 0U; i < MIC_FRAME_SAMPLES; i++) {
            float v = ((float)s_work[i] - mean) / 32768.0f;
            acc += v * v;
            float a = (v < 0.0f) ? -v : v;
            if (a > pk) {
                pk = a;
            }
        }
        float rms = sqrtf(acc / (float)MIC_FRAME_SAMPLES);
        float db  = (rms > 1e-5f) ? (20.0f * log10f(rms)) : -100.0f;
        float pdb = (pk > 1e-5f) ? (20.0f * log10f(pk)) : -100.0f;
        if (db < -90.0f) { db = -90.0f; }
        if (pdb < -90.0f) { pdb = -90.0f; }
        /* fast attack, slow release, like a VU meter */
        s_db = (db > s_db) ? db : ((0.8f * s_db) + (0.2f * db));
        peak_hold = (pdb > peak_hold) ? pdb : (peak_hold - 0.5f);
        s_pk = peak_hold;
    }
}

bool mic_start(void)
{
    s_ok = pdm_init();
    if (!s_ok) {
        return false;
    }
    return (pdPASS == xTaskCreate(mic_task, "mic", MIC_TASK_STACK, NULL, MIC_TASK_PRIO, NULL));
}

bool mic_ok(void)
{
    return s_ok;
}

float mic_level_dbfs(void)
{
    return s_db;
}

float mic_peak_dbfs(void)
{
    return s_pk;
}

bool mic_latest_frame(int16_t out[MIC_FRAME_SAMPLES], uint32_t *cursor)
{
    if (*cursor == s_frame_seq) {
        return false;
    }
    uint32_t irq = Cy_SysLib_EnterCriticalSection();
    memcpy(out, s_buf[s_active ^ 1U], sizeof(s_buf[0]));
    *cursor = s_frame_seq;
    Cy_SysLib_ExitCriticalSection(irq);
    return true;
}
