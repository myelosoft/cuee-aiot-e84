/*******************************************************************************
 * ai_link.h — CM33 side of the on-board AI (models live and run on CM55)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Moves windows and model files through the 128 KB exchange buffer, keeps the
 * models on the flash (/cuee/ai_<source>.cai) and loads them at boot.
 ******************************************************************************/
#ifndef AI_LINK_H
#define AI_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "app_shared.h"

bool ai_link_start(void);

int  ai_link_src(const char *name);          /* "motion"/"sound"/"radar"/"0".."2" -> 0..2, -1 */
const char *ai_link_src_name(uint32_t src);

/* Exclusive use of the exchange buffer (web upload streams straight into it).
 * Returns false if busy for longer than wait_ms. */
bool ai_link_lock(uint32_t wait_ms);
void ai_link_unlock(void);

/* With the lock held. Capture: on success *len bytes of the raw window are at
 * ai_xbuf(). Load: the model file (len bytes) is already at ai_xbuf(). */
bool ai_link_capture(uint32_t src, uint32_t *len, char *err, size_t cap);
bool ai_link_load(uint32_t src, uint32_t len, bool save, char *err, size_t cap);

bool ai_link_unload(uint32_t src);
bool ai_link_threshold(uint32_t src, uint32_t percent);

/* Latest published state (copy) */
bool ai_link_state(shm_ai_t *out);

#endif /* AI_LINK_H */
