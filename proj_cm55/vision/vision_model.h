/*******************************************************************************
 * vision_model.h — description of a compiled-in neural network
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * proj_cm55/vision/models/model_det.c and model_cls.c are written by
 * tools/vision/pt2fw.py. Each one defines a vision_model_desc_t that carries
 * the Vela-compiled .tflite plus everything the firmware needs to feed it and
 * to decode its outputs. Nothing here depends on the hardware, so the decode
 * code can be unit-tested on a PC.
 ******************************************************************************/
#ifndef VISION_MODEL_H
#define VISION_MODEL_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Largest network input the preprocessing buffers are sized for. */
#define VISION_MAX_IN_W        (320U)
#define VISION_MAX_IN_H        (320U)

/* Where the model arrays go. Default: read-only data in the QSPI flash (XIP);
 * the NPU streams the weights from there. Define VISION_MODEL_PLACEMENT to a
 * section attribute to move them (for example into SOCMEM). */
#ifndef VISION_MODEL_PLACEMENT
#define VISION_MODEL_PLACEMENT
#endif

typedef enum {
    VISION_TASK_CLASSIFY = 0,
    VISION_TASK_DETECT   = 1,
} vision_task_t;

typedef enum {
    VISION_OUT_BOX = 0,    /* detector: per-cell box distribution logits (4 * reg_max) */
    VISION_OUT_CLS = 1,    /* detector: per-cell class logits; classifier: logits      */
} vision_out_kind_t;

/* One output tensor, in TFLite output order. Detector outputs are NHWC
 * [1, h, w, c]; the classifier output is [1, c] (h = w = 1, stride 0). */
typedef struct {
    uint8_t  kind;         /* vision_out_kind_t */
    uint8_t  stride;       /* input pixels per cell (8 / 16 / 32), 0 for classifiers */
    uint16_t h;
    uint16_t w;
    uint16_t c;
    float    scale;        /* real = scale * (q - zp) */
    int32_t  zp;
} vision_out_desc_t;

typedef struct {
    const char              *name;
    vision_task_t            task;
    const uint8_t           *bin;         /* Vela-optimised .tflite */
    uint32_t                 bin_len;
    uint32_t                 arena_size;  /* bytes of tensor arena to reserve */
    uint16_t                 in_w;
    uint16_t                 in_h;        /* input is [1, in_h, in_w, 3] int8 RGB */
    float                    in_scale;    /* real (0..1) = in_scale * (q - in_zp) */
    int32_t                  in_zp;
    uint16_t                 reg_max;     /* DFL bins per box side (16), 1 = direct */
    uint16_t                 n_classes;
    const char *const       *labels;
    uint16_t                 n_outs;
    const vision_out_desc_t *outs;
    float                    est_ms;      /* Vela's estimate, for the UI */
} vision_model_desc_t;

/* Present when the generated file is linked in (weak: a build may drop one). */
extern const vision_model_desc_t vision_model_det __attribute__((weak));
extern const vision_model_desc_t vision_model_cls __attribute__((weak));

#ifdef __cplusplus
}
#endif

#endif /* VISION_MODEL_H */
