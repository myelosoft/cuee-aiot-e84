/*******************************************************************************
 * vision.h — OV7675 camera + Ethos-U55 inference (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Threads
 *   vision task  frames -> preprocess -> NPU -> decode -> results
 *   GFX task     everything on the shared 3.3 V I2C bus (camera registers),
 *                the CM33 power request, and the LCD preview
 * Requests may come from the LCD (GFX task) or from the web through CM33
 * commands (also executed in the GFX task); they are plain flags.
 ******************************************************************************/
#ifndef VISION_H
#define VISION_H

#include <stdint.h>
#include <stdbool.h>
#include "app_shared.h"
#include "vision_model.h"
#include "vision_post.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t           frame_no;
    uint8_t            mode;               /* VIS_MODE_* the result belongs to  */
    uint8_t            n_det;
    uint8_t            n_top;
    vision_det_t       det[SHM_VIS_MAX_DET];   /* camera pixels             */
    uint16_t           top_cls[SHM_VIS_TOPK];
    float              top_p[SHM_VIS_TOPK];
    vision_xform_t     xf;                 /* network <-> camera mapping        */
    const vision_model_desc_t *model;      /* NULL: no inference on this frame  */
} vision_result_t;

typedef struct {
    const uint16_t        *frame;          /* VIS_CAM_W x VIS_CAM_H RGB565      */
    const vision_result_t *res;
    bool                   fresh;          /* a newer frame than last time      */
} vision_view_t;

/* Start the vision task (call once, from the GFX task, after display init). */
bool vision_init(void);

/* Requests (any task) */
void vision_request_enable(bool on);
void vision_request_mode(uint8_t mode);
void vision_request_conf(uint8_t pct);
void vision_request_opts(uint8_t opts);

/* Current settings / status (any task) */
bool    vision_enabled(void);
uint8_t vision_mode(void);
uint8_t vision_conf(void);
uint8_t vision_opts(void);
bool    vision_camera_ok(void);
bool    vision_npu_ok(void);
bool    vision_status(shm_vision_t *out);  /* consistent copy of shm.vision  */

/* GFX task only */
void vision_gfx_service(void);             /* every app_core tick             */
bool vision_view(vision_view_t *v);        /* latest frame + its result       */
/* Scale the view's frame into an RGB565 image (nearest neighbour). */
void vision_render(const vision_view_t *v, uint16_t *dst, uint16_t dw, uint16_t dh);

#ifdef __cplusplus
}
#endif

#endif /* VISION_H */
