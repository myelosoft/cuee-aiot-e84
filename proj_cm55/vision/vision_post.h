/*******************************************************************************
 * vision_post.h — decode network outputs (YOLO boxes + NMS, classifier top-k)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pure C, no hardware access (unit-tested on the host against Ultralytics).
 ******************************************************************************/
#ifndef VISION_POST_H
#define VISION_POST_H

#include <stdint.h>
#include "vision_model.h"
#include "vision_pre.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VISION_MAX_CANDIDATES  (300U)

typedef struct {
    float    x0, y0, x1, y1;   /* camera pixels after vision_map_box(); network pixels before */
    float    score;            /* 0..1 */
    uint16_t cls;
} vision_det_t;

/* YOLOv8 / YOLO11 style head: per level box logits (4 * reg_max, DFL) and
 * class logits. `outs[i]` points at the int8 data of output i, in the order
 * of m->outs. Returns the number of boxes written (sorted by score). */
uint32_t vision_decode_yolo(const vision_model_desc_t *m, const int8_t *const *outs,
                            float conf_thr, float iou_thr, bool class_agnostic,
                            vision_det_t *dets, uint32_t max_dets);

/* Map boxes from network input pixels back to camera pixels and clip them to
 * the camera frame (cam_w x cam_h). Boxes that end up empty are dropped.
 * Returns the new count. */
uint32_t vision_map_boxes(vision_det_t *dets, uint32_t n, const vision_xform_t *xf,
                          uint16_t cam_w, uint16_t cam_h);

/* Classifier: softmax over the logits and the k best classes. */
uint32_t vision_topk(const vision_model_desc_t *m, const int8_t *logits, uint32_t k,
                     uint16_t *cls, float *prob);

float vision_iou(const vision_det_t *a, const vision_det_t *b);

#ifdef __cplusplus
}
#endif

#endif /* VISION_POST_H */
