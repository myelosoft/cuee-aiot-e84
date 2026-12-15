/*******************************************************************************
 * settings.h — saved settings (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Small named records in /cuee/<name>.cfg on the LittleFS volume. Records are
 * stored as the same "a=1&b=2" text the web API takes, so loading one is the
 * same call as the web page making that change.
 *
 * Writes are queued and done by a low-priority task ~0.5 s later (a flash
 * erase stops this core for up to a second), so callers never block. Several
 * changes to one record in a row become one write.
 ******************************************************************************/
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SETTINGS_MAX_LEN   (4608U)    /* largest record (a PEM CA + margin) */

bool settings_start(void);

/* Read a record into buf (NUL-terminated). Returns length, or -1 if absent. */
int  settings_get(const char *name, char *buf, size_t cap);

/* Queue a write (data copied). len 0 with data NULL = delete the record. */
bool settings_put(const char *name, const char *data, size_t len);
bool settings_erase(const char *name);

/* Delete every record (factory reset of the settings, files elsewhere stay). */
bool settings_erase_all(void);

uint32_t settings_pending(void);       /* writes still queued */

#endif /* SETTINGS_H */
