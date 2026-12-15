/*******************************************************************************
 * vision_pre.h — camera frame (RGB565) -> int8 network input
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pure C, no hardware access: the same code runs in the host unit test.
 * The maths matches tools/vision/pt2fw.py (calibration preprocessing), so the
 * quantisation ranges the converter measured are the ones the board sees.
 ******************************************************************************/
#ifndef VISION_PRE_H
#define VISION_PRE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VISION_FIT_LETTERBOX   = 0,   /* detection: keep aspect, pad with grey 114  */
    VISION_FIT_CENTER_CROP = 1,   /* classification: square centre crop         */
} vision_fit_t;

/* How network-input coordinates map back to camera pixels:
 *   cam_x = crop_x + (net_x - pad_x) / scale                                   */
typedef struct {
    float   scale;
    int32_t pad_x, pad_y;         /* letterbox padding in network pixels        */
    int32_t crop_x, crop_y;       /* top-left of the used camera region         */
    int32_t crop_w, crop_h;       /* size of the used camera region             */
} vision_xform_t;

/* Pixel options for sensors that deliver another order */
#define VISION_PIX_SWAP_BYTES  (1U << 0)   /* big-endian RGB565 words           */
#define VISION_PIX_SWAP_RB     (1U << 1)   /* BGR565                            */

/* lut[v] = quantised network input for the 8-bit channel value v */
void vision_pre_make_lut(int8_t lut[256], float in_scale, int32_t in_zp);

/* Resize (nearest neighbour) + quantise one RGB565 frame into an
 * int8 HWC tensor of dst_w x dst_h x 3. */
void vision_preprocess(const uint16_t *src, uint16_t src_w, uint16_t src_h,
                       vision_fit_t fit, uint32_t pix_flags,
                       const int8_t lut[256],
                       int8_t *dst, uint16_t dst_w, uint16_t dst_h,
                       vision_xform_t *xf);

/* RGB565 -> 8-bit channels, the way the converter expands them */
static inline void vision_rgb565_unpack(uint16_t p, uint32_t pix_flags,
                                        uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (0U != (pix_flags & VISION_PIX_SWAP_BYTES)) {
        p = (uint16_t)((p >> 8) | (p << 8));
    }
    uint8_t r5 = (uint8_t)(p >> 11);
    uint8_t g6 = (uint8_t)((p >> 5) & 0x3FU);
    uint8_t b5 = (uint8_t)(p & 0x1FU);
    uint8_t rr = (uint8_t)((r5 << 3) | (r5 >> 2));
    uint8_t gg = (uint8_t)((g6 << 2) | (g6 >> 4));
    uint8_t bb = (uint8_t)((b5 << 3) | (b5 >> 2));
    if (0U != (pix_flags & VISION_PIX_SWAP_RB)) {
        uint8_t t = rr;
        rr = bb;
        bb = t;
    }
    *r = rr;
    *g = gg;
    *b = bb;
}

#ifdef __cplusplus
}
#endif

#endif /* VISION_PRE_H */
