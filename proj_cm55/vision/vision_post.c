/*******************************************************************************
 * vision_post.c — decode network outputs (YOLO boxes + NMS, classifier top-k)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Detector head (Ultralytics YOLOv8 / YOLO11 "Detect"), per level of stride s:
 *   box output [h, w, 4 * R]  logits of the distance distribution for the
 *                             sides left, top, right, bottom (R bins each, DFL)
 *   cls output [h, w, nc]     class logits (sigmoid gives the score)
 * Cell (x, y) has its anchor at ((x + 0.5) * s, (y + 0.5) * s); a side's
 * distance is s * sum(i * softmax(bins)_i). With R = 1 the logit is the
 * distance itself.
 ******************************************************************************/
#include "vision_post.h"

#include <math.h>
#include <string.h>

static vision_det_t s_cand[VISION_MAX_CANDIDATES];
static uint8_t      s_supp[VISION_MAX_CANDIDATES];

float vision_iou(const vision_det_t *a, const vision_det_t *b)
{
    float ix0 = fmaxf(a->x0, b->x0);
    float iy0 = fmaxf(a->y0, b->y0);
    float ix1 = fminf(a->x1, b->x1);
    float iy1 = fminf(a->y1, b->y1);
    float iw = ix1 - ix0, ih = iy1 - iy0;
    if ((iw <= 0.0f) || (ih <= 0.0f)) {
        return 0.0f;
    }
    float inter = iw * ih;
    float ua = ((a->x1 - a->x0) * (a->y1 - a->y0)) + ((b->x1 - b->x0) * (b->y1 - b->y0)) - inter;
    return (ua > 0.0f) ? (inter / ua) : 0.0f;
}

static const vision_out_desc_t *find_box(const vision_model_desc_t *m, uint8_t stride, uint32_t *idx)
{
    for (uint32_t i = 0U; i < m->n_outs; i++) {
        if ((VISION_OUT_BOX == m->outs[i].kind) && (m->outs[i].stride == stride)) {
            *idx = i;
            return &m->outs[i];
        }
    }
    return NULL;
}

/* Keep the best VISION_MAX_CANDIDATES boxes: append while there is room,
 * afterwards replace the weakest one. */
static void add_candidate(uint32_t *n, const vision_det_t *d)
{
    if (*n < VISION_MAX_CANDIDATES) {
        s_cand[(*n)++] = *d;
        return;
    }
    uint32_t lo = 0U;
    for (uint32_t i = 1U; i < VISION_MAX_CANDIDATES; i++) {
        if (s_cand[i].score < s_cand[lo].score) {
            lo = i;
        }
    }
    if (d->score > s_cand[lo].score) {
        s_cand[lo] = *d;
    }
}

static void sort_by_score(vision_det_t *a, uint32_t n)
{
    for (uint32_t i = 1U; i < n; i++) {           /* insertion sort, n <= 300 */
        vision_det_t k = a[i];
        int32_t j = (int32_t)i - 1;
        while ((j >= 0) && (a[j].score < k.score)) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = k;
    }
}

uint32_t vision_decode_yolo(const vision_model_desc_t *m, const int8_t *const *outs,
                            float conf_thr, float iou_thr, bool class_agnostic,
                            vision_det_t *dets, uint32_t max_dets)
{
    uint32_t n = 0U;
    float ex[256];

    if ((NULL == m) || (NULL == outs) || (VISION_TASK_DETECT != m->task) || (0U == m->reg_max) ||
        (m->reg_max > 32U)) {
        return 0U;
    }
    if (conf_thr < 0.01f) { conf_thr = 0.01f; }
    if (conf_thr > 0.99f) { conf_thr = 0.99f; }
    const float logit_thr = logf(conf_thr / (1.0f - conf_thr));
    const uint32_t R = m->reg_max;
    const uint32_t nc = m->n_classes;

    for (uint32_t oi = 0U; oi < m->n_outs; oi++) {
        const vision_out_desc_t *co = &m->outs[oi];
        if ((VISION_OUT_CLS != co->kind) || (co->c != nc) || (NULL == outs[oi])) {
            continue;
        }
        uint32_t bi;
        const vision_out_desc_t *bo = find_box(m, co->stride, &bi);
        if ((NULL == bo) || (bo->h != co->h) || (bo->w != co->w) || (bo->c != (4U * R)) ||
            (NULL == outs[bi])) {
            continue;
        }
        /* threshold in the quantised domain: q >= q_thr  <=>  score >= conf */
        float qf = ceilf((logit_thr / co->scale) + (float)co->zp);
        if (qf > 127.0f) {
            continue;
        }
        const int32_t q_thr = (qf < -128.0f) ? -128 : (int32_t)qf;
        /* exp(-(d * scale)) for the DFL softmax, d = max - q in 0..255 */
        for (uint32_t d = 0U; d < 256U; d++) {
            ex[d] = expf(-(float)d * bo->scale);
        }
        const int8_t *cls = outs[oi];
        const int8_t *box = outs[bi];
        const float s = (float)co->stride;

        for (uint32_t y = 0U; y < co->h; y++) {
            for (uint32_t x = 0U; x < co->w; x++) {
                const uint32_t cell = (y * co->w) + x;
                const int8_t *c = &cls[cell * nc];
                int32_t best = -129, arg = 0;
                for (uint32_t k = 0U; k < nc; k++) {
                    if (c[k] > best) {
                        best = c[k];
                        arg = (int32_t)k;
                    }
                }
                if (best < q_thr) {
                    continue;
                }
                const float logit = (float)(best - co->zp) * co->scale;
                vision_det_t d;
                d.score = 1.0f / (1.0f + expf(-logit));
                d.cls = (uint16_t)arg;
                float dist[4];
                const int8_t *b = &box[cell * 4U * R];
                for (uint32_t side = 0U; side < 4U; side++) {
                    const int8_t *bins = &b[side * R];
                    if (1U == R) {
                        dist[side] = (float)(bins[0] - bo->zp) * bo->scale;
                        continue;
                    }
                    int32_t mx = bins[0];
                    for (uint32_t i = 1U; i < R; i++) {
                        if (bins[i] > mx) {
                            mx = bins[i];
                        }
                    }
                    float sum = 0.0f, acc = 0.0f;
                    for (uint32_t i = 0U; i < R; i++) {
                        float e = ex[(uint32_t)(mx - bins[i])];
                        sum += e;
                        acc += e * (float)i;
                    }
                    dist[side] = acc / sum;
                }
                const float ax = (float)x + 0.5f, ay = (float)y + 0.5f;
                d.x0 = (ax - dist[0]) * s;
                d.y0 = (ay - dist[1]) * s;
                d.x1 = (ax + dist[2]) * s;
                d.y1 = (ay + dist[3]) * s;
                add_candidate(&n, &d);
            }
        }
    }

    sort_by_score(s_cand, n);
    memset(s_supp, 0, sizeof(s_supp));
    uint32_t kept = 0U;
    for (uint32_t i = 0U; (i < n) && (kept < max_dets); i++) {
        if (0U != s_supp[i]) {
            continue;
        }
        dets[kept++] = s_cand[i];
        for (uint32_t j = i + 1U; j < n; j++) {
            if ((0U == s_supp[j]) && (class_agnostic || (s_cand[j].cls == s_cand[i].cls)) &&
                (vision_iou(&s_cand[i], &s_cand[j]) > iou_thr)) {
                s_supp[j] = 1U;
            }
        }
    }
    return kept;
}

uint32_t vision_map_boxes(vision_det_t *dets, uint32_t n, const vision_xform_t *xf,
                          uint16_t cam_w, uint16_t cam_h)
{
    uint32_t out = 0U;
    const float inv = (xf->scale > 0.0f) ? (1.0f / xf->scale) : 1.0f;
    for (uint32_t i = 0U; i < n; i++) {
        vision_det_t d = dets[i];
        d.x0 = (float)xf->crop_x + ((d.x0 - (float)xf->pad_x) * inv);
        d.x1 = (float)xf->crop_x + ((d.x1 - (float)xf->pad_x) * inv);
        d.y0 = (float)xf->crop_y + ((d.y0 - (float)xf->pad_y) * inv);
        d.y1 = (float)xf->crop_y + ((d.y1 - (float)xf->pad_y) * inv);
        d.x0 = fmaxf(0.0f, fminf(d.x0, (float)cam_w));
        d.x1 = fmaxf(0.0f, fminf(d.x1, (float)cam_w));
        d.y0 = fmaxf(0.0f, fminf(d.y0, (float)cam_h));
        d.y1 = fmaxf(0.0f, fminf(d.y1, (float)cam_h));
        if (((d.x1 - d.x0) >= 1.0f) && ((d.y1 - d.y0) >= 1.0f)) {
            dets[out++] = d;
        }
    }
    return out;
}

uint32_t vision_topk(const vision_model_desc_t *m, const int8_t *logits, uint32_t k,
                     uint16_t *cls, float *prob)
{
    if ((NULL == m) || (NULL == logits) || (0U == m->n_outs) || (0U == k)) {
        return 0U;
    }
    const vision_out_desc_t *o = &m->outs[0];
    const uint32_t nc = o->c;
    if (k > nc) {
        k = nc;
    }
    int32_t mx = -128;
    for (uint32_t i = 0U; i < nc; i++) {
        if (logits[i] > mx) {
            mx = logits[i];
        }
    }
    float ex[256];
    for (uint32_t d = 0U; d < 256U; d++) {
        ex[d] = expf(-(float)d * o->scale);
    }
    float sum = 0.0f;
    for (uint32_t i = 0U; i < nc; i++) {
        sum += ex[(uint32_t)(mx - logits[i])];
    }
    /* partial selection of the k largest logits (k is small) */
    for (uint32_t j = 0U; j < k; j++) {
        int32_t bv = -129;
        uint32_t bi = 0U;
        for (uint32_t i = 0U; i < nc; i++) {
            bool taken = false;
            for (uint32_t t = 0U; t < j; t++) {
                if (cls[t] == i) {
                    taken = true;
                    break;
                }
            }
            if (!taken && (logits[i] > bv)) {
                bv = logits[i];
                bi = i;
            }
        }
        cls[j] = (uint16_t)bi;
        prob[j] = ex[(uint32_t)(mx - bv)] / sum;
    }
    return k;
}
