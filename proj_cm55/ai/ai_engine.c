/*******************************************************************************
 * ai_engine.c — on-board AI for motion, sound and radar (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Rings (filled by other tasks, read here; single writer each):
 *   sound  24576 int16 (1.5 s)      written by the mic task, 1024 at a time
 *   radar  64 range profiles (3.2 s) written by the radar task, 1 per 10 chirps
 *   motion 128 IMU samples (2.5 s)   copied here from shm.imu (CM33, 50 Hz)
 * A reader copies a window, then checks the writer did not lap it meanwhile.
 ******************************************************************************/
#include "ai_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cy_pdl.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "ai_dsp.h"
#include "ai_model.h"
#include "mic.h"
#include "radar.h"

#define AI_TASK_STACK       (2048U)                 /* words */
#define AI_TASK_PRIO        (tskIDLE_PRIORITY + 1U)
#define AI_POLL_MS          (50U)
#define AI_RUN_MS           (500U)

#define SND_RING            (24576U)
#define RAD_RING            (64U)
#define MOT_RING            (128U)

/*----------------------------------------------------------------------------*/
static int16_t          *s_snd;                      /* SND_RING             */
static volatile uint32_t s_snd_count;                /* samples written      */
static float            *s_rad;                      /* RAD_RING x 32        */
static volatile uint32_t s_rad_count;                /* profiles written     */
static ai_radar_prof_t   s_rad_prof;
static float             s_mot[MOT_RING][AI_MOTION_AXES];
static uint32_t          s_mot_count;
static uint32_t          s_imu_seen;

static uint8_t          *s_blob[AI_SOURCES];         /* model files (heap)   */
static ai_model_t        s_model[AI_SOURCES];
static int               s_thr_override[AI_SOURCES]; /* percent, -1 = model  */

static QueueHandle_t     s_cmdq;
static shm_ai_t          s_pub;                      /* what we publish      */
static bool              s_ready;

typedef struct {
    bool     active;
    uint8_t  src;
    uint32_t target;                                 /* count to reach       */
    TickType_t deadline;
} capture_t;
static capture_t s_cap;

/* scratch for one window + features (the task is the only user) */
static float   s_feat[AI_FEATS_MAX];
static float   s_scratch[2U * AI_HIDDEN_MAX];
static uint8_t *s_win;                               /* max raw window       */

/*============================================================================*
 * feeds
 *============================================================================*/
void ai_feed_audio(const int16_t *s, uint32_t n)
{
    if (!s_ready) {
        return;
    }
    uint32_t c = s_snd_count;
    for (uint32_t i = 0U; i < n; i++) {
        s_snd[(c + i) % SND_RING] = s[i];
    }
    __DMB();
    s_snd_count = c + n;
}

void ai_feed_radar(const uint16_t *chirp, uint32_t n)
{
    if (!s_ready || (AI_RADAR_CHIRP != n)) {
        return;
    }
    float prof[AI_RADAR_BINS];
    if (ai_radar_chirp(&s_rad_prof, chirp, prof)) {
        uint32_t c = s_rad_count;
        memcpy(&s_rad[(c % RAD_RING) * AI_RADAR_BINS], prof, sizeof(prof));
        __DMB();
        s_rad_count = c + 1U;
    }
}

static void pull_imu(void)
{
    shm_imu_ring_t *r = &app_shm()->imu;
    uint32_t c = r->count;
    __DMB();
    if ((c - s_imu_seen) > AI_IMU_RING_LEN) {
        s_imu_seen = c - AI_IMU_RING_LEN;            /* we were late: skip */
    }
    while (s_imu_seen != c) {
        memcpy(s_mot[s_mot_count % MOT_RING], r->s[s_imu_seen % AI_IMU_RING_LEN], sizeof(s_mot[0]));
        s_mot_count++;
        s_imu_seen++;
    }
}

/*============================================================================*
 * windows
 *============================================================================*/
static uint32_t src_count(uint32_t src)
{
    return (AI_SRC_MOTION == src) ? s_mot_count : (AI_SRC_SOUND == src) ? s_snd_count : s_rad_count;
}

static uint32_t src_len(uint32_t src)
{
    return (AI_SRC_MOTION == src) ? AI_MOTION_N : (AI_SRC_SOUND == src) ? AI_SOUND_N : AI_RADAR_STEPS;
}

/* Copy the newest window of a source into s_win (raw capture format).
 * Returns false if there is not a full window yet or the writer lapped us. */
static bool get_window(uint32_t src)
{
    uint32_t n = src_len(src);
    uint32_t end = src_count(src);
    __DMB();
    if (end < n) {
        return false;
    }
    uint32_t start = end - n;
    if (AI_SRC_MOTION == src) {
        float *o = (float *)(void *)s_win;
        for (uint32_t i = 0U; i < n; i++) {
            memcpy(&o[i * AI_MOTION_AXES], s_mot[(start + i) % MOT_RING], sizeof(s_mot[0]));
        }
        return true;                                  /* written by this task */
    }
    if (AI_SRC_SOUND == src) {
        int16_t *o = (int16_t *)(void *)s_win;
        for (uint32_t i = 0U; i < n; i++) {
            o[i] = s_snd[(start + i) % SND_RING];
        }
    } else {
        float *o = (float *)(void *)s_win;
        for (uint32_t i = 0U; i < n; i++) {
            memcpy(&o[i * AI_RADAR_BINS], &s_rad[((start + i) % RAD_RING) * AI_RADAR_BINS],
                   AI_RADAR_BINS * sizeof(float));
        }
    }
    __DMB();
    uint32_t ring = (AI_SRC_SOUND == src) ? SND_RING : RAD_RING;
    return (src_count(src) - start) <= ring;          /* nothing overwritten */
}

static bool data_ok(uint32_t src)
{
    static uint32_t last[AI_SOURCES];
    static TickType_t moved[AI_SOURCES];
    uint32_t c = src_count(src);
    TickType_t now = xTaskGetTickCount();
    if (c != last[src]) {
        last[src] = c;
        moved[src] = now;
    }
    return (0U != c) && ((now - moved[src]) < pdMS_TO_TICKS(1500));
}

/*============================================================================*
 * commands
 *============================================================================*/
static void xb_answer(int32_t status, uint32_t len, const char *msg)
{
    s_pub.xb_status = status;
    s_pub.xb_len = len;
    (void)snprintf(s_pub.xb_msg, sizeof(s_pub.xb_msg), "%s", (NULL != msg) ? msg : "");
    s_pub.xb_done++;
}

static void fill_pub_model(uint32_t src)
{
    shm_ai_src_t *p = &s_pub.src[src];
    const ai_model_t *m = &s_model[src];
    p->loaded = (NULL != s_blob[src]) ? 1U : 0U;
    p->n_labels = p->loaded ? m->n_out : 0U;
    p->top = -1;
    p->score = 0U;
    memset(p->prob, 0, sizeof(p->prob));
    p->runs = 0U;
    p->infer_us = 0U;
    float thr = (s_thr_override[src] >= 0) ? ((float)s_thr_override[src] / 100.0f) : m->threshold;
    p->threshold = p->loaded ? (uint8_t)((thr * 100.0f) + 0.5f) : 0U;
    (void)snprintf(p->name, sizeof(p->name), "%s", p->loaded ? m->name : "");
    for (uint32_t i = 0U; i < AI_SHM_LABELS; i++) {
        (void)snprintf(p->labels[i], sizeof(p->labels[i]), "%s", (p->loaded && (i < m->n_out)) ? m->labels[i] : "");
    }
}

static void do_load(uint32_t src, uint32_t len)
{
    if ((src >= AI_SOURCES) || (len > AI_XBUF_SIZE) || (len > AI_MODEL_MAX_BYTES)) {
        xb_answer(-1, 0U, "bad source or size");
        return;
    }
    uint8_t *blob = malloc(len + 4U);
    if (NULL == blob) {
        xb_answer(-1, 0U, "CM55 out of memory");
        return;
    }
    memcpy(blob, ai_xbuf(), len);
    ai_model_t m;
    const char *why = ai_model_parse(blob, len, (int)src, ai_src_feats(src), &m);
    if (NULL != why) {
        free(blob);
        xb_answer(-2, 0U, why);
        return;
    }
    free(s_blob[src]);
    s_blob[src] = blob;
    s_model[src] = m;
    s_thr_override[src] = -1;
    fill_pub_model(src);
    printf("[AI] %s model \"%s\" loaded: %u labels, %u-%u-%u-%u\r\n", ai_src_name(src), m.name,
           (unsigned)m.n_out, (unsigned)m.n_in, (unsigned)m.n_h1, (unsigned)m.n_h2, (unsigned)m.n_out);
    xb_answer(0, 0U, "loaded");
}

static void handle(const app_cmd_t *c)
{
    uint32_t src = c->arg0;
    switch ((app_cmd_id_t)c->id) {
    case CMD_AI_CAPTURE:
        if (src >= AI_SOURCES) {
            xb_answer(-1, 0U, "bad source");
            break;
        }
        s_cap.active = true;
        s_cap.src = (uint8_t)src;
        s_cap.target = src_count(src) + src_len(src);       /* a fresh window */
        s_cap.deadline = xTaskGetTickCount() + pdMS_TO_TICKS(ai_src_window_ms(src) + 1500U);
        break;
    case CMD_AI_LOAD:
        do_load(src, (uint32_t)c->arg1);
        break;
    case CMD_AI_UNLOAD:
        if (src < AI_SOURCES) {
            free(s_blob[src]);
            s_blob[src] = NULL;
            memset(&s_model[src], 0, sizeof(s_model[src]));
            fill_pub_model(src);
        }
        break;
    case CMD_AI_THRESH:
        if ((src < AI_SOURCES) && (c->arg1 >= 0) && (c->arg1 <= 100)) {
            s_thr_override[src] = (int)c->arg1;
            s_pub.src[src].threshold = (uint8_t)c->arg1;
        }
        break;
    default:
        break;
    }
}

void ai_command(const app_cmd_t *c)
{
    if (NULL != s_cmdq) {
        (void)xQueueSend(s_cmdq, c, 0);
    }
}

/*============================================================================*
 * inference
 *============================================================================*/
static void run_model(uint32_t src)
{
    const ai_model_t *m = &s_model[src];
    shm_ai_src_t *p = &s_pub.src[src];
    if (!get_window(src)) {
        return;
    }
    uint32_t t0 = DWT->CYCCNT;
    if (AI_SRC_MOTION == src) {
        ai_motion_features((const float *)(const void *)s_win, s_feat);
    } else if (AI_SRC_SOUND == src) {
        ai_sound_features((const int16_t *)(const void *)s_win, s_feat);
    } else {
        ai_radar_features((const float *)(const void *)s_win, s_feat);
    }
    float prob[AI_LABELS_MAX];
    ai_model_run(m, s_feat, prob, s_scratch);
    uint32_t cyc = DWT->CYCCNT - t0;
    uint32_t us = cyc / ((SystemCoreClock / 1000000U) ? (SystemCoreClock / 1000000U) : 1U);
    p->infer_us = (us > 65535U) ? 65535U : (uint16_t)us;

    uint32_t best = 0U;
    for (uint32_t i = 0U; i < m->n_out; i++) {
        p->prob[i] = (uint8_t)((prob[i] * 100.0f) + 0.5f);
        if (prob[i] > prob[best]) {
            best = i;
        }
    }
    p->score = p->prob[best];
    p->top = (p->score >= p->threshold) ? (int8_t)best : (int8_t)-1;
    p->runs++;
}

static TickType_t s_next_run;

/* one 50 ms step of the task (separate so the PC tests can drive it) */
static void ai_step(void)
{
    {
        pull_imu();

        app_cmd_t c;
        while (pdTRUE == xQueueReceive(s_cmdq, &c, 0)) {
            handle(&c);
        }

        if (s_cap.active) {
            if ((int32_t)(src_count(s_cap.src) - s_cap.target) >= 0) {
                s_cap.active = false;
                if (get_window(s_cap.src)) {
                    uint32_t n = ai_src_raw_bytes(s_cap.src);
                    memcpy(ai_xbuf(), s_win, n);
                    xb_answer(0, n, "ok");
                } else {
                    xb_answer(-1, 0U, "window overwritten, try again");
                }
            } else if ((int32_t)(xTaskGetTickCount() - s_cap.deadline) >= 0) {
                s_cap.active = false;
                xb_answer(-1, 0U, "sensor sends no data");
            }
        }

        TickType_t now = xTaskGetTickCount();
        if ((int32_t)(now - s_next_run) >= 0) {
            s_next_run = now + pdMS_TO_TICKS(AI_RUN_MS);
            for (uint32_t s = 0U; s < AI_SOURCES; s++) {
                s_pub.src[s].data_ok = data_ok(s) ? 1U : 0U;
                if ((NULL != s_blob[s]) && s_pub.src[s].data_ok) {
                    run_model(s);
                }
            }
        }
        shm_publish(&app_shm()->ai, &s_pub, sizeof(s_pub));
    }
}

static void ai_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    s_next_run = last;
    s_pub.alive = 1U;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(AI_POLL_MS));
        ai_step();
    }
}

bool ai_start(void)
{
    ai_dsp_init();
    s_snd = malloc(SND_RING * sizeof(int16_t));
    s_rad = malloc(RAD_RING * AI_RADAR_BINS * sizeof(float));
    uint32_t win = ai_src_raw_bytes(AI_SRC_SOUND);
    for (uint32_t s = 0U; s < AI_SOURCES; s++) {
        win = (ai_src_raw_bytes(s) > win) ? ai_src_raw_bytes(s) : win;
        s_thr_override[s] = -1;
    }
    s_win = malloc(win);
    s_cmdq = xQueueCreate(8U, sizeof(app_cmd_t));
    if ((NULL == s_snd) || (NULL == s_rad) || (NULL == s_win) || (NULL == s_cmdq)) {
        printf("[AI] not started: out of memory\r\n");
        return false;
    }
    memset(&s_pub, 0, sizeof(s_pub));
    s_imu_seen = app_shm()->imu.count;
    s_ready = true;
    return pdPASS == xTaskCreate(ai_task, "ai", AI_TASK_STACK, NULL, AI_TASK_PRIO, NULL);
}

bool ai_get(shm_ai_t *out)
{
    return shm_read(&app_shm()->ai, out, sizeof(*out));
}
