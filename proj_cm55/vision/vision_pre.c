/*******************************************************************************
 * vision_pre.c — camera frame (RGB565) -> int8 network input
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "vision_pre.h"
#include "vision_model.h"

#include <math.h>
#include <string.h>

#define LETTERBOX_FILL  (114U)

void vision_pre_make_lut(int8_t lut[256], float in_scale, int32_t in_zp)
{
    for (int v = 0; v < 256; v++) {
        float real = (float)v / 255.0f;
        int32_t q = (int32_t)lrintf(real / in_scale) + in_zp;
        if (q < -128) { q = -128; }
        if (q > 127)  { q = 127; }
        lut[v] = (int8_t)q;
    }
}

/* Area resampling ("box filter", like OpenCV INTER_AREA) with Q8 weights.
 * Output pixel i covers source interval [i*r, (i+1)*r), r = src/dst; each
 * source pixel contributes its overlap. Integer maths, so tools/vision/pt2fw.py
 * reproduces it bit for bit when it prepares calibration images. */
#define AREA_MAX_TAPS   (8U)          /* enough for a 7x reduction */

typedef struct {
    uint16_t start;
    uint8_t  n;
    uint8_t  _pad;
    uint16_t w[AREA_MAX_TAPS];        /* sum to 256 */
} area_tap_t;

static void area_table(area_tap_t *t, uint32_t dst, uint32_t src, uint32_t offset)
{
    const double r = (double)src / (double)dst;
    for (uint32_t i = 0U; i < dst; i++) {
        double a0 = (double)i * r, a1 = (double)(i + 1U) * r;
        uint32_t s0 = (uint32_t)a0;
        uint32_t n = 0U;
        double wf[AREA_MAX_TAPS];
        for (uint32_t s = s0; (s < src) && ((double)s < a1) && (n < AREA_MAX_TAPS); s++) {
            double lo = (a0 > (double)s) ? a0 : (double)s;
            double hi = (a1 < (double)(s + 1U)) ? a1 : (double)(s + 1U);
            wf[n++] = (hi - lo) / r;
        }
        if (0U == n) {                 /* cannot happen for dst <= 8 * src */
            s0 = src - 1U;
            wf[n++] = 1.0;
        }
        uint32_t sum = 0U;
        double frac[AREA_MAX_TAPS];
        for (uint32_t k = 0U; k < n; k++) {
            double v = wf[k] * 256.0;
            t[i].w[k] = (uint16_t)v;   /* floor */
            frac[k] = v - (double)t[i].w[k];
            sum += t[i].w[k];
        }
        while (sum < 256U) {           /* largest remainder, lowest index on ties */
            uint32_t best = 0U;
            for (uint32_t k = 1U; k < n; k++) {
                if (frac[k] > frac[best]) {
                    best = k;
                }
            }
            t[i].w[best]++;
            frac[best] = -1.0;
            sum++;
        }
        t[i].start = (uint16_t)(s0 + offset);
        t[i].n = (uint8_t)n;
    }
}

void vision_preprocess(const uint16_t *src, uint16_t src_w, uint16_t src_h,
                       vision_fit_t fit, uint32_t pix_flags,
                       const int8_t lut[256],
                       int8_t *dst, uint16_t dst_w, uint16_t dst_h,
                       vision_xform_t *xf)
{
    static area_tap_t tx[VISION_MAX_IN_W], ty[VISION_MAX_IN_H];
    static uint32_t   hrow[VISION_MAX_IN_W * 3U];
    uint32_t nw, nh, px = 0U, py = 0U;
    uint32_t cx = 0U, cy = 0U, cw = src_w, ch = src_h;

    if ((dst_w > VISION_MAX_IN_W) || (dst_h > VISION_MAX_IN_H) || (0U == src_w) || (0U == src_h)) {
        return;
    }
    if (VISION_FIT_CENTER_CROP == fit) {
        uint32_t side = (src_w < src_h) ? src_w : src_h;
        cx = (src_w - side) / 2U;
        cy = (src_h - side) / 2U;
        cw = side;
        ch = side;
        nw = dst_w;
        nh = dst_h;
    } else {
        double s = fmin((double)dst_w / (double)src_w, (double)dst_h / (double)src_h);
        nw = (uint32_t)((double)src_w * s + 0.5);
        nh = (uint32_t)((double)src_h * s + 0.5);
        if (nw < 1U) { nw = 1U; }
        if (nh < 1U) { nh = 1U; }
        if (nw > dst_w) { nw = dst_w; }
        if (nh > dst_h) { nh = dst_h; }
        px = (dst_w - nw) / 2U;
        py = (dst_h - nh) / 2U;
    }
    area_table(tx, nw, cw, cx);
    area_table(ty, nh, ch, cy);

    if (NULL != xf) {
        xf->scale  = (float)nw / (float)cw;
        xf->pad_x  = (int32_t)px;
        xf->pad_y  = (int32_t)py;
        xf->crop_x = (int32_t)cx;
        xf->crop_y = (int32_t)cy;
        xf->crop_w = (int32_t)cw;
        xf->crop_h = (int32_t)ch;
    }

    const int8_t fill = lut[LETTERBOX_FILL];
    int8_t *o = dst;
    for (uint32_t y = 0U; y < dst_h; y++) {
        if ((y < py) || (y >= (py + nh))) {
            memset(o, fill, (size_t)dst_w * 3U);
            o += (size_t)dst_w * 3U;
            continue;
        }
        /* vertical taps x horizontal taps, accumulated in Q16 */
        const area_tap_t *vy = &ty[y - py];
        memset(hrow, 0, sizeof(uint32_t) * nw * 3U);
        for (uint32_t k = 0U; k < vy->n; k++) {
            const uint16_t *row = &src[((uint32_t)vy->start + k) * src_w];
            const uint32_t wy = vy->w[k];
            for (uint32_t i = 0U; i < nw; i++) {
                const area_tap_t *hx = &tx[i];
                uint32_t ar = 0U, ag = 0U, ab = 0U;
                for (uint32_t j = 0U; j < hx->n; j++) {
                    uint8_t r, g, b;
                    vision_rgb565_unpack(row[hx->start + j], pix_flags, &r, &g, &b);
                    ar += hx->w[j] * r;
                    ag += hx->w[j] * g;
                    ab += hx->w[j] * b;
                }
                hrow[(i * 3U) + 0U] += wy * ar;
                hrow[(i * 3U) + 1U] += wy * ag;
                hrow[(i * 3U) + 2U] += wy * ab;
            }
        }
        uint32_t x = 0U;
        for (; x < px; x++) {
            *o++ = fill; *o++ = fill; *o++ = fill;
        }
        for (uint32_t i = 0U; i < (nw * 3U); i++, o++) {
            *o = lut[(hrow[i] + 32768U) >> 16];
        }
        x += nw;
        for (; x < dst_w; x++) {
            *o++ = fill; *o++ = fill; *o++ = fill;
        }
    }
}
