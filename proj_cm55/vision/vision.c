/*******************************************************************************
 * vision.c — OV7675 camera + Ethos-U55 inference (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Data path (one QVGA RGB565 frame = 150 KB):
 *
 *   OV7675 --DVP/DMA--> s_dma[2]  (driver double buffer, written by AXI DMAC)
 *        vision task: invalidate D-cache, copy the completed buffer into the
 *        "work" slot, preprocess it, run the NPU, decode, then hand the slot
 *        and its result to the GFX task (triple buffering: work/ready/shown).
 *
 * Memory (heap in SOCMEM, all allocated on the first start):
 *   2 x DMA frame + 3 x slot ≈ 750 KB, network input ≤ 300 KB, tensor arena
 *   (largest linked model, ~450 KB for YOLOv8n 256x192).
 * Model weights stay in the QSPI flash; the NPU reads them through XIP.
 ******************************************************************************/
#include "vision.h"
#include "xip_guard.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cybsp.h"
#include "FreeRTOS.h"
#include "task.h"

#include "mtb_ml.h"
#include "mtb_ml_model.h"
#include "mtb_dvp_camera_ov7675.h"

#include "app_core.h"
#include "display.h"
#include "vision_pre.h"

/* register helpers of the OV7675 driver (not in its header) */
extern cy_rslt_t I2C_Read_OV7675_Reg(CySCB_Type *base, uint8_t device_addr, uint8_t regAddr,
                                     uint8_t *rxBuff, uint32_t rxSize);
extern cy_rslt_t I2C_Write_OV7675_Reg(CySCB_Type *base, uint8_t device_addr, uint8_t regAddr,
                                      uint8_t val);

/*----------------------------------------------------------------------------*/
#define CAM_W                 (VIS_CAM_W)
#define CAM_H                 (VIS_CAM_H)
#define FRAME_PIXELS          (CAM_W * CAM_H)
#define FRAME_BYTES           (FRAME_PIXELS * 2U)
#define N_SLOTS               (3U)

#define VISION_TASK_STACK     (configMINIMAL_STACK_SIZE * 8U)     /* 16 KB */
#define VISION_TASK_PRIO      (configMAX_PRIORITIES - 3)
#define NPU_IRQ_PRIORITY      (3U)

#define CAM_POWER_SETTLE_MS   (30U)
#define CAM_POWER_TIMEOUT_MS  (1500U)
#define CAM_NO_FRAME_MS       (2000U)
#define CAM_SKIP_FRAMES       (2U)        /* first frames after power-up       */
#define PREVIEW_PERIOD_MS     (200U)      /* web preview refresh               */
#define STATUS_PERIOD_MS      (250U)      /* shm.vision refresh while idle     */
#define NMS_IOU               (0.50f)

/* The driver's ISR flips `active_frame` at VSYNC: the buffer it names is the
 * one that has just been completed (Infineon deploy-vision reads the same
 * index). Set to 0 if a board ever shows torn frames. */
#ifndef VISION_READY_IS_ACTIVE
#define VISION_READY_IS_ACTIVE (1)
#endif

typedef enum {
    CAM_OFF = 0,
    CAM_WAIT_POWER,
    CAM_INIT,
    CAM_ON,
    CAM_FAILED,
} cam_state_t;

/*----------------------------------------------------------------------------*/
/* requests */
static volatile bool    s_req_enable;
static volatile uint8_t s_req_mode = VIS_MODE_DETECT;
static volatile uint8_t s_req_conf = 35U;
static volatile uint8_t s_req_opts = VIS_OPT_MIRROR;   /* the driver enables mirror */

/* camera (GFX task owns the state machine) */
static vg_lite_buffer_t      s_dma[2];
static bool                  s_frame_ready;     /* written by the camera ISR */
static bool                  s_active_frame;
static volatile cam_state_t  s_cam = CAM_OFF;
static TickType_t            s_cam_t0;
static uint8_t               s_cam_opts_hw = 0xFFU;
static char                  s_cam_err[48];
static volatile bool         s_buffers_ready;

/* frames handed between the vision and GFX tasks */
static uint16_t        *s_slot[N_SLOTS];
static vision_result_t  s_res[N_SLOTS];
static uint8_t          s_work = 0U, s_ready = 1U, s_shown = 2U;
static bool             s_ready_new;

/* NPU */
static int8_t                    *s_input;
static size_t                     s_input_size;
static uint8_t                   *s_arena;
static uint32_t                   s_arena_size;
static mtb_ml_model_t            *s_model;
static const vision_model_desc_t *s_model_desc;
static bool                       s_npu_ok;
static int8_t                     s_lut[256];

/* status */
static volatile uint8_t s_state = VIS_STATE_OFF;
static char             s_detail[48] = "stopped";
static uint32_t         s_frames, s_infers, s_result_id, s_arena_used;
static float            s_cam_fps, s_fps, s_t_pre, s_t_npu, s_t_post;
static uint32_t         s_preview_no;
static vision_result_t  s_last;           /* last result, for periodic status  */

/*----------------------------------------------------------------------------*/
static const vision_model_desc_t *model_for(uint8_t mode)
{
    if (VIS_MODE_DETECT == mode) {
        return (&vision_model_det != NULL) ? &vision_model_det : NULL;
    }
    return (&vision_model_cls != NULL) ? &vision_model_cls : NULL;
}

static float ms_since(uint32_t cyc0)
{
    return (float)(DWT->CYCCNT - cyc0) / ((float)SystemCoreClock / 1000.0f);
}

static void set_detail(const char *t)
{
    strncpy(s_detail, t, sizeof(s_detail) - 1U);
    s_detail[sizeof(s_detail) - 1U] = '\0';
}

/*============================================================================*
 * Requests / getters
 *============================================================================*/
void vision_request_enable(bool on)    { s_req_enable = on; }
void vision_request_mode(uint8_t mode) { if (mode <= VIS_MODE_DETECT) { s_req_mode = mode; } }
void vision_request_opts(uint8_t opts) { s_req_opts = (uint8_t)(opts & 0x0FU); }
void vision_request_conf(uint8_t pct)
{
    if (pct < 5U) { pct = 5U; }
    if (pct > 95U) { pct = 95U; }
    s_req_conf = pct;
}

bool    vision_enabled(void)   { return s_req_enable; }
uint8_t vision_mode(void)      { return s_req_mode; }
uint8_t vision_conf(void)      { return s_req_conf; }
uint8_t vision_opts(void)      { return s_req_opts; }
bool    vision_camera_ok(void) { return CAM_ON == s_cam; }
bool    vision_npu_ok(void)    { return s_npu_ok; }

bool vision_status(shm_vision_t *out)
{
    return shm_read(&app_shm()->vision, out, sizeof(*out));
}

/*============================================================================*
 * Camera control — GFX task (owner of the 3.3 V I2C bus)
 *============================================================================*/
static void cam_apply_opts(void)
{
    uint8_t opts = s_req_opts;
    uint8_t v = 0U;
    if (0U != (opts & VIS_OPT_MIRROR)) { v |= OV7675_MVFP_MIRROR_MASK; }
    if (0U != (opts & VIS_OPT_FLIP))   { v |= 0x10U; }
    uint8_t cur = 0U;
    if (CY_RSLT_SUCCESS == I2C_Read_OV7675_Reg(CYBSP_I2C_CAM_CONTROLLER_HW, OV7675_I2C_ADDR,
                                               OV7675_MVFP_REG, &cur, 1U)) {
        cur = (uint8_t)((cur & (uint8_t)~0x30U) | v);
        (void)I2C_Write_OV7675_Reg(CYBSP_I2C_CAM_CONTROLLER_HW, OV7675_I2C_ADDR,
                                   OV7675_MVFP_REG, cur);
    }
    s_cam_opts_hw = opts;
}

static void cam_fail(const char *why)
{
    strncpy(s_cam_err, why, sizeof(s_cam_err) - 1U);
    s_cam_err[sizeof(s_cam_err) - 1U] = '\0';
    (void)app_core_to_cm33(CMD_CAM_POWER, 0U, 0);
    s_cam = CAM_FAILED;
}

void vision_gfx_service(void)
{
    const TickType_t now = xTaskGetTickCount();
    const shm_cm33_sensors_t *s33 = app_core_s33();

    switch (s_cam) {
    case CAM_OFF:
        if (s_req_enable && s_buffers_ready) {
            s_cam_err[0] = '\0';
            if (app_core_to_cm33(CMD_CAM_POWER, 0U, 1)) {
                s_cam_t0 = now;
                s_cam = CAM_WAIT_POWER;
            }
        }
        break;

    case CAM_WAIT_POWER:
        if (!s_req_enable) {
            (void)app_core_to_cm33(CMD_CAM_POWER, 0U, 0);
            s_cam = CAM_OFF;
        } else if ((0U != s33->cam_power) &&
                   ((now - s_cam_t0) >= pdMS_TO_TICKS(CAM_POWER_SETTLE_MS))) {
            s_cam = CAM_INIT;               /* next tick: the UI shows "starting" first */
        } else if ((now - s_cam_t0) >= pdMS_TO_TICKS(CAM_POWER_TIMEOUT_MS)) {
            cam_fail("CM33 did not switch the camera on");
        }
        break;

    case CAM_INIT: {
        /* Programs DMA + XCLK and ~100 sensor registers (about 0.4 s, the LCD
         * pauses once). Fails at the first register read if no OV7675. */
        s_frame_ready = false;
        cy_rslt_t r = mtb_dvp_cam_ov7675_init(s_dma, &g_i2c3v3_ctx, &s_frame_ready, &s_active_frame);
        if (CY_RSLT_SUCCESS == r) {
            cam_apply_opts();
            s_cam = CAM_ON;
        } else {
            cam_fail("OV7675 not answering on I2C 0x21");
        }
        break;
    }

    case CAM_ON:
        if (!s_req_enable) {
            (void)app_core_to_cm33(CMD_CAM_POWER, 0U, 0);
            s_cam = CAM_OFF;
        } else if (s_req_opts != s_cam_opts_hw) {
            cam_apply_opts();
        }
        break;

    case CAM_FAILED:
    default:
        if (!s_req_enable) {
            s_cam = CAM_OFF;
        }
        break;
    }
}

/*============================================================================*
 * Frame hand-over (vision -> GFX)
 *============================================================================*/
static void publish_slot(void)
{
    taskENTER_CRITICAL();
    uint8_t t = s_ready;
    s_ready = s_work;
    s_work = t;
    s_ready_new = true;
    taskEXIT_CRITICAL();
}

bool vision_view(vision_view_t *v)
{
    bool fresh = false;
    taskENTER_CRITICAL();
    if (s_ready_new) {
        uint8_t t = s_shown;
        s_shown = s_ready;
        s_ready = t;
        s_ready_new = false;
        fresh = true;
    }
    uint8_t shown = s_shown;
    taskEXIT_CRITICAL();
    if ((NULL == s_slot[shown]) || (0U == s_res[shown].frame_no)) {
        return false;
    }
    v->frame = s_slot[shown];
    v->res = &s_res[shown];
    v->fresh = fresh;
    return true;
}

void vision_render(const vision_view_t *v, uint16_t *dst, uint16_t dw, uint16_t dh)
{
    static uint16_t xs[800];
    const uint8_t opts = s_req_opts;
    if ((NULL == v) || (NULL == v->frame) || (dw > 800U)) {
        return;
    }
    for (uint32_t x = 0U; x < dw; x++) {
        xs[x] = (uint16_t)((x * CAM_W) / dw);
    }
    const bool swap_b = (0U != (opts & VIS_OPT_SWAP_BYTES));
    const bool swap_c = (0U != (opts & VIS_OPT_SWAP_RB));
    for (uint32_t y = 0U; y < dh; y++) {
        const uint16_t *row = &v->frame[((y * CAM_H) / dh) * CAM_W];
        uint16_t *o = &dst[y * dw];
        for (uint32_t x = 0U; x < dw; x++) {
            uint16_t p = row[xs[x]];
            if (swap_b) {
                p = (uint16_t)((p >> 8) | (p << 8));
            }
            if (swap_c) {
                p = (uint16_t)((p & 0x07E0U) | (p >> 11) | ((p & 0x1FU) << 11));
            }
            o[x] = p;
        }
    }
}

/*============================================================================*
 * Web preview: 2x2 average into the shared, non-cacheable window
 *============================================================================*/
static void write_preview(const uint16_t *src)
{
    shm_vis_frame_t hdr;
    if (!shm_read(&app_shm()->vision_frame, &hdr, sizeof(hdr))) {
        return;
    }
    const uint32_t next = (0U == hdr.frame_no) ? 0U : (hdr.buf ^ 1U);
    uint16_t *out = (uint16_t *)vis_preview_buf(next);
    const uint32_t opts = s_req_opts;
    for (uint32_t y = 0U; y < VIS_PREVIEW_H; y++) {
        const uint16_t *r0 = &src[(y * 2U) * CAM_W];
        const uint16_t *r1 = r0 + CAM_W;
        for (uint32_t x = 0U; x < VIS_PREVIEW_W; x++) {
            uint32_t r = 0U, g = 0U, b = 0U;
            const uint16_t px[4] = { r0[2U * x], r0[(2U * x) + 1U], r1[2U * x], r1[(2U * x) + 1U] };
            for (uint32_t k = 0U; k < 4U; k++) {
                uint8_t rr, gg, bb;
                vision_rgb565_unpack(px[k], opts, &rr, &gg, &bb);
                r += rr; g += gg; b += bb;
            }
            r >>= 2; g >>= 2; b >>= 2;
            out[(y * VIS_PREVIEW_W) + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }
    hdr.frame_no = ++s_preview_no;
    hdr.buf = (uint8_t)next;
    shm_publish(&app_shm()->vision_frame, &hdr, sizeof(hdr));
}

/*============================================================================*
 * Status to shared memory (vision task)
 *============================================================================*/
static void copy_label(char *dst, size_t n, const vision_model_desc_t *m, uint16_t cls)
{
    const char *l = ((NULL != m) && (NULL != m->labels) && (cls < m->n_classes)) ? m->labels[cls] : "?";
    strncpy(dst, l, n - 1U);
    dst[n - 1U] = '\0';
}

static void publish_status(const vision_result_t *r)
{
    shm_vision_t v;
    memset(&v, 0, sizeof(v));
    v.state      = s_state;
    v.mode       = s_req_mode;
    v.conf_pct   = s_req_conf;
    v.opts       = s_req_opts;
    v.has_cls    = (NULL != model_for(VIS_MODE_CLASSIFY)) ? 1U : 0U;
    v.has_det    = (NULL != model_for(VIS_MODE_DETECT)) ? 1U : 0U;
    v.frames     = s_frames;
    v.inferences = s_infers;
    v.result_id  = s_result_id;
    v.cam_fps    = s_cam_fps;
    v.fps        = s_fps;
    v.infer_ms   = s_t_npu;
    v.pre_ms     = s_t_pre;
    v.post_ms    = s_t_post;
    v.arena_used = s_arena_used;
    if (NULL != s_model_desc) {
        v.in_w   = s_model_desc->in_w;
        v.in_h   = s_model_desc->in_h;
        v.est_ms = s_model_desc->est_ms;
        strncpy(v.model, s_model_desc->name, sizeof(v.model) - 1U);
    }
    if (v.has_cls) {
        strncpy(v.cls_model, model_for(VIS_MODE_CLASSIFY)->name, sizeof(v.cls_model) - 1U);
    }
    if (v.has_det) {
        strncpy(v.det_model, model_for(VIS_MODE_DETECT)->name, sizeof(v.det_model) - 1U);
    }
    strncpy(v.detail, s_detail, sizeof(v.detail) - 1U);
    if ((NULL != r) && (NULL != r->model)) {
        v.n_det = r->n_det;
        for (uint32_t i = 0U; i < r->n_det; i++) {
            const vision_det_t *d = &r->det[i];
            v.det[i].x0 = (uint16_t)lroundf(d->x0);
            v.det[i].y0 = (uint16_t)lroundf(d->y0);
            v.det[i].x1 = (uint16_t)lroundf(d->x1);
            v.det[i].y1 = (uint16_t)lroundf(d->y1);
            v.det[i].cls = d->cls;
            v.det[i].score = (uint8_t)lroundf(d->score * 100.0f);
            copy_label(v.det[i].label, sizeof(v.det[i].label), r->model, d->cls);
        }
        v.n_top = r->n_top;
        for (uint32_t i = 0U; i < r->n_top; i++) {
            v.top[i].cls = r->top_cls[i];
            v.top[i].prob = (uint8_t)lroundf(r->top_p[i] * 100.0f);
            copy_label(v.top[i].label, sizeof(v.top[i].label), r->model, r->top_cls[i]);
        }
    }
    shm_publish(&app_shm()->vision, &v, sizeof(v));
}

/*============================================================================*
 * NPU / model
 *============================================================================*/
static bool alloc_buffers(void)
{
    if (s_buffers_ready) {
        return true;
    }
    size_t in_max = 0U;
    uint32_t arena_max = 0U;
    for (uint8_t m = 0U; m <= VIS_MODE_DETECT; m++) {
        const vision_model_desc_t *d = model_for(m);
        if (NULL != d) {
            size_t in = (size_t)d->in_w * d->in_h * 3U;
            in_max = (in > in_max) ? in : in_max;
            arena_max = (d->arena_size > arena_max) ? d->arena_size : arena_max;
        }
    }
    for (uint32_t i = 0U; i < 2U; i++) {
        void *p = aligned_alloc(32U, FRAME_BYTES);
        if (NULL == p) {
            return false;
        }
        memset(p, 0, FRAME_BYTES);
        SCB_CleanInvalidateDCache_by_Addr(p, (int32_t)FRAME_BYTES);
        memset(&s_dma[i], 0, sizeof(s_dma[i]));
        s_dma[i].width = CAM_W;
        s_dma[i].height = CAM_H;
        s_dma[i].stride = CAM_W * 2U;
        s_dma[i].format = VG_LITE_BGR565;
        s_dma[i].memory = p;
        s_dma[i].address = (uint32_t)(uintptr_t)p;
    }
    for (uint32_t i = 0U; i < N_SLOTS; i++) {
        s_slot[i] = (uint16_t *)aligned_alloc(32U, FRAME_BYTES);
        if (NULL == s_slot[i]) {
            return false;
        }
        memset(s_slot[i], 0, FRAME_BYTES);
    }
    if (in_max > 0U) {
        s_input_size = (in_max + 31U) & ~(size_t)31U;
        s_input = (int8_t *)aligned_alloc(32U, s_input_size);
        s_arena_size = (arena_max + 31U) & ~31U;
        s_arena = (uint8_t *)aligned_alloc(32U, s_arena_size);
        if ((NULL == s_input) || (NULL == s_arena)) {
            return false;
        }
    }
    s_buffers_ready = true;
    return true;
}

static void unload_model(void)
{
    if (NULL != s_model) {
        (void)mtb_ml_model_deinit(s_model);
        s_model = NULL;
    }
    s_model_desc = NULL;
}

static bool load_model(const vision_model_desc_t *d)
{
    if (s_model_desc == d) {
        return (NULL != s_model);
    }
    unload_model();
    if (NULL == d) {
        return false;
    }
    if (!s_npu_ok) {
        if (CY_RSLT_SUCCESS != mtb_ml_init(NPU_IRQ_PRIORITY)) {
            set_detail("Ethos-U55 init failed");
            return false;
        }
        s_npu_ok = true;
    }
    mtb_ml_model_bin_t bin = {
        .name       = { 0 },
        .model_bin  = d->bin,
        .model_size = d->bin_len,
        .arena_size = (int)d->arena_size,
    };
    strncpy(bin.name, d->name, sizeof(bin.name) - 1U);
    mtb_ml_model_buffer_t buf = { .tensor_arena = s_arena, .tensor_arena_size = s_arena_size };
    if (CY_RSLT_SUCCESS != mtb_ml_model_init(&bin, &buf, &s_model)) {
        s_model = NULL;
        set_detail("model does not fit the tensor arena");
        return false;
    }
    /* Check the generated description against the real tensors. */
    for (uint32_t i = 0U; i < d->n_outs; i++) {
        MTB_ML_DATA_T *p = NULL;
        size_t sz = 0U;
        int *dims = NULL, dlen = 0, zp = 0;
        float sc = 0.0f;
        if ((CY_RSLT_SUCCESS != mtb_ml_model_get_output_detail(s_model, (int)i, &p, &sz, &dims, &dlen, &zp, &sc)) ||
            (sz != ((size_t)d->outs[i].h * d->outs[i].w * d->outs[i].c)) || (zp != d->outs[i].zp)) {
            unload_model();
            set_detail("model outputs differ from model_*.c");
            return false;
        }
    }
    if ((size_t)mtb_ml_model_get_input_size(s_model) != ((size_t)d->in_w * d->in_h * 3U)) {
        unload_model();
        set_detail("model input differs from model_*.c");
        return false;
    }
    vision_pre_make_lut(s_lut, d->in_scale, d->in_zp);
    memset(&s_last, 0, sizeof(s_last));
    s_arena_used = (uint32_t)s_model->buffer_size;
    s_model_desc = d;
    return true;
}

/* preprocess + NPU + decode one frame into s_res[s_work] */
static void infer(const uint16_t *frame, vision_result_t *r)
{
    const vision_model_desc_t *d = s_model_desc;
    const bool det = (VISION_TASK_DETECT == d->task);
    uint32_t c0 = DWT->CYCCNT;
    vision_preprocess(frame, CAM_W, CAM_H, det ? VISION_FIT_LETTERBOX : VISION_FIT_CENTER_CROP,
                      s_req_opts & (VIS_OPT_SWAP_BYTES | VIS_OPT_SWAP_RB), s_lut,
                      s_input, d->in_w, d->in_h, &r->xf);
    s_t_pre = ms_since(c0);

    c0 = DWT->CYCCNT;
    /* The NPU reads weights from QSPI: hold off flash writes (xip_guard.h). */
    xip_guard_cm55_npu_busy(true);
    cy_rslt_t run = mtb_ml_model_run(s_model, s_input);
    xip_guard_cm55_npu_busy(false);
    if (CY_RSLT_SUCCESS != run) {
        set_detail("inference failed");
        r->model = NULL;
        return;
    }
    s_t_npu = ms_since(c0);

    c0 = DWT->CYCCNT;
    const int8_t *outs[8] = { NULL };
    for (uint32_t i = 0U; (i < d->n_outs) && (i < 8U); i++) {
        MTB_ML_DATA_T *p = NULL;
        size_t sz = 0U;
        int *dims = NULL, dlen = 0, zp = 0;
        float sc = 0.0f;
        /* The Ethos-U driver already invalidated the output tensors
         * (MTB_ML_ETHOSU_CACHE_MGMT_ALL_LAYERS, the middleware default). */
        if (CY_RSLT_SUCCESS == mtb_ml_model_get_output_detail(s_model, (int)i, &p, &sz, &dims, &dlen, &zp, &sc)) {
            outs[i] = (const int8_t *)p;
        }
    }
    r->model = d;
    r->mode = det ? VIS_MODE_DETECT : VIS_MODE_CLASSIFY;
    r->n_det = 0U;
    r->n_top = 0U;
    if (det) {
        uint32_t n = vision_decode_yolo(d, outs, (float)s_req_conf / 100.0f, NMS_IOU, false,
                                        r->det, SHM_VIS_MAX_DET);
        r->n_det = (uint8_t)vision_map_boxes(r->det, n, &r->xf, CAM_W, CAM_H);
    } else {
        r->n_top = (uint8_t)vision_topk(d, outs[0], SHM_VIS_TOPK, r->top_cls, r->top_p);
    }
    s_t_post = ms_since(c0);
    s_infers++;
}

/*============================================================================*
 * Task
 *============================================================================*/
static void vision_task(void *arg)
{
    (void)arg;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    TickType_t last_status = 0U, last_preview = 0U, last_frame = 0U;
    TickType_t fps_t0 = xTaskGetTickCount();
    uint32_t fps_frames = 0U, fps_infers = 0U, skip = 0U;
    bool was_on = false;

    for (;;) {
        const TickType_t now = xTaskGetTickCount();
        bool publish_now = false;

        if (!s_req_enable) {
            if (VIS_STATE_OFF != s_state) {
                s_state = VIS_STATE_OFF;
                set_detail("stopped");
                publish_now = true;
            }
            was_on = false;
        } else if (!alloc_buffers()) {
            s_state = VIS_STATE_ERROR;
            set_detail("not enough memory for the camera buffers");
        } else if (!load_model(model_for(s_req_mode))) {
            s_state = VIS_STATE_ERROR;
            if (NULL == model_for(s_req_mode)) {
                set_detail("no model for this mode in the firmware");
            }
        } else {
            switch (s_cam) {
            case CAM_OFF:
            case CAM_WAIT_POWER:
            case CAM_INIT:
                s_state = VIS_STATE_STARTING;
                set_detail("starting camera");
                was_on = false;
                break;
            case CAM_FAILED:
                s_state = VIS_STATE_NO_CAMERA;
                set_detail(s_cam_err);
                break;
            case CAM_ON:
            default:
                if (!was_on) {
                    was_on = true;
                    last_frame = now;
                    skip = CAM_SKIP_FRAMES;
                    s_state = VIS_STATE_RUNNING;
                    set_detail("waiting for frames");
                }
                if (*(volatile bool *)&s_frame_ready) {
                    *(volatile bool *)&s_frame_ready = false;
                    __DMB();
                    const uint32_t idx = (VISION_READY_IS_ACTIVE != 0) ? (s_active_frame ? 1U : 0U)
                                                                       : (s_active_frame ? 0U : 1U);
                    const uint16_t *src = (const uint16_t *)s_dma[idx].memory;
                    SCB_InvalidateDCache_by_Addr((void *)src, (int32_t)FRAME_BYTES);
                    last_frame = now;
                    s_frames++;
                    fps_frames++;
                    if (skip > 0U) {
                        skip--;
                        break;
                    }
                    uint16_t *slot = s_slot[s_work];
                    memcpy(slot, src, FRAME_BYTES);
                    vision_result_t *r = &s_res[s_work];
                    memset(r, 0, sizeof(*r));
                    r->frame_no = s_frames;
                    infer(slot, r);
                    if (NULL != r->model) {
                        fps_infers++;
                        s_result_id++;
                        s_state = VIS_STATE_RUNNING;
                        set_detail("running");
                    }
                    if ((now - last_preview) >= pdMS_TO_TICKS(PREVIEW_PERIOD_MS)) {
                        last_preview = now;
                        write_preview(slot);
                    }
                    if (NULL != r->model) {
                        s_last = *r;
                    }
                    publish_status(r);
                    last_status = now;
                    publish_slot();
                } else if ((now - last_frame) >= pdMS_TO_TICKS(CAM_NO_FRAME_MS)) {
                    s_state = VIS_STATE_NO_CAMERA;
                    set_detail("camera found but no frames arrive");
                }
                break;
            }
        }

        if ((now - fps_t0) >= pdMS_TO_TICKS(1000U)) {
            float dt = (float)(now - fps_t0) / (float)configTICK_RATE_HZ;
            s_cam_fps = (float)fps_frames / dt;
            s_fps = (float)fps_infers / dt;
            fps_frames = 0U;
            fps_infers = 0U;
            fps_t0 = now;
        }
        if (publish_now || ((now - last_status) >= pdMS_TO_TICKS(STATUS_PERIOD_MS))) {
            last_status = now;
            publish_status((VIS_STATE_RUNNING == s_state) ? &s_last : NULL);
        }
        if ((CAM_ON == s_cam) && s_req_enable) {
            vTaskDelay(pdMS_TO_TICKS(2));       /* poll the frame flag */
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}

bool vision_init(void)
{
    publish_status(NULL);
    return (pdPASS == xTaskCreate(vision_task, "vision", VISION_TASK_STACK, NULL, VISION_TASK_PRIO, NULL));
}
