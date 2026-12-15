/*******************************************************************************
 * ai_engine.h — on-board AI for motion, sound and radar (CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Keeps a rolling window of each sensor, answers "capture a window" requests
 * (AI Studio records training samples this way), loads CAI1 models sent by
 * CM33 and classifies every 0.5 s. Results go to shm.ai (CM33 shows them on
 * the web, in MQTT telemetry, as rule variables).
 ******************************************************************************/
#ifndef AI_ENGINE_H
#define AI_ENGINE_H

#include <stdint.h>
#include <stdbool.h>
#include "app_shared.h"

bool ai_start(void);

/* feeds, called from the sensor tasks (cheap, never block) */
void ai_feed_audio(const int16_t *s, uint32_t n);          /* 16 kHz mono  */
void ai_feed_radar(const uint16_t *chirp, uint32_t n);     /* one chirp    */

/* CMD_AI_* from CM33 (called by app_core) */
void ai_command(const app_cmd_t *c);

/* for the LCD: copy of what is published */
bool ai_get(shm_ai_t *out);

#endif /* AI_ENGINE_H */
