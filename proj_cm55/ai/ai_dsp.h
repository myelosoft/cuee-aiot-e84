/*******************************************************************************
 * ai_dsp.h — feature extraction for the on-board AI (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * The SAME maths exists three times and must stay identical:
 *   proj_cm55/ai/ai_dsp.c        (this file: runs on the board)
 *   proj_cm33_ns/web/ai_studio.js (the browser computes features to train)
 *   tools/ai/cuee_ai.py           (Python, for training outside the browser)
 * tests/host/ai_parity.sh checks that all three agree.
 *
 * Raw windows (what "Record" captures and what the model looks at):
 *   motion  2 s of IMU at 50 Hz:  100 x {ax, ay, az [m/s2], gx, gy, gz [dps]}
 *   sound   1 s of microphone:    16000 int16 at 16 kHz
 *   radar   1 s of range profiles: 20 x 32 floats (20 Hz, see ai_radar_*)
 ******************************************************************************/
#ifndef AI_DSP_H
#define AI_DSP_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { AI_SRC_MOTION = 0, AI_SRC_SOUND = 1, AI_SRC_RADAR = 2, AI_SRC_COUNT = 3 };

/* motion */
#define AI_MOTION_RATE_HZ     (50U)
#define AI_MOTION_N           (100U)            /* samples per window      */
#define AI_MOTION_AXES        (6U)
#define AI_MOTION_DFT_K       (10U)             /* 0.5 .. 5 Hz              */
#define AI_MOTION_FEATS       (AI_MOTION_AXES * (6U + AI_MOTION_DFT_K))   /* 96 */

/* sound */
#define AI_SOUND_RATE_HZ      (16000U)
#define AI_SOUND_N            (16000U)
#define AI_SOUND_FFT          (1024U)
#define AI_SOUND_FRAMES       (15U)             /* hop = FFT size           */
#define AI_SOUND_MELS         (24U)
#define AI_SOUND_FMIN         (50.0f)
#define AI_SOUND_FMAX         (8000.0f)
/* 15 x 24 log-mel, then per band the mean and the max over the 15 frames
 * (these two do not care WHERE in the second a clap happened) */
#define AI_SOUND_FEATS        ((AI_SOUND_FRAMES + 2U) * AI_SOUND_MELS)    /* 408 */

/* radar: one 128-sample chirp per frame at 200 fps, 10 frames per profile */
#define AI_RADAR_CHIRP        (128U)
#define AI_RADAR_BINS         (32U)             /* range bins kept (1..32)  */
#define AI_RADAR_AVG          (10U)             /* frames per profile        */
#define AI_RADAR_STEPS        (20U)             /* profiles per window (1 s) */
#define AI_RADAR_GROUP        (16U)             /* bins after pairing        */
#define AI_RADAR_FEATS        ((AI_RADAR_STEPS + 1U) * AI_RADAR_GROUP)    /* 336 */

#define AI_FEATS_MAX          (AI_SOUND_FEATS)

/* Window length in samples / profiles and seconds, per source */
uint32_t ai_src_feats(uint32_t src);
uint32_t ai_src_raw_bytes(uint32_t src);
uint32_t ai_src_window_ms(uint32_t src);
const char *ai_src_name(uint32_t src);

void ai_dsp_init(void);                         /* twiddle / window tables */

void ai_motion_features(const float in[AI_MOTION_N * AI_MOTION_AXES], float out[AI_MOTION_FEATS]);
void ai_sound_features(const int16_t in[AI_SOUND_N], float out[AI_SOUND_FEATS]);
void ai_radar_features(const float in[AI_RADAR_STEPS * AI_RADAR_BINS], float out[AI_RADAR_FEATS]);

/* Radar profile builder (board only): feed every chirp, get a profile every
 * AI_RADAR_AVG chirps. Returns true when out[] holds a new profile. */
typedef struct {
    float    acc[AI_RADAR_BINS];
    uint32_t n;
} ai_radar_prof_t;
bool ai_radar_chirp(ai_radar_prof_t *st, const uint16_t chirp[AI_RADAR_CHIRP], float out[AI_RADAR_BINS]);

#ifdef __cplusplus
}
#endif

#endif /* AI_DSP_H */
