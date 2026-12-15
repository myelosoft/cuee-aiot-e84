/*******************************************************************************
 * storage.h — LittleFS on the QSPI flash (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Volume: QSPI offset 0x00C00000 .. 0x04000000 (52 MB, 208 x 256 KB blocks),
 * above every code image. Same window and geometry as the TESAIoT SDK, so a
 * board that ran their firmware keeps its files and both can read the volume.
 * Every erase / program parks CM55 first (shared/include/xip_guard.h).
 ******************************************************************************/
#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Mount (format only if there is no valid volume). Call from main() before
 * CM55 is started: a format then needs no guard. */
bool storage_init(void);

/* From here on every erase/program asks CM55 to park. Call right before
 * Cy_SysEnableCM55(); also clears a handshake block left by a warm reset. */
void storage_guard_arm(void);

bool        storage_ready(void);
const char *storage_status(void);          /* one line for the web page */

/* Whole-file helpers. Paths are absolute ("/cuee/mqtt.cfg"). Reads are safe
 * at any time; writes block the caller for the flash program/erase time. */
int  storage_read(const char *path, void *buf, size_t cap);       /* -1 = missing */
bool storage_write(const char *path, const void *buf, size_t len); /* atomic */
bool storage_remove(const char *path);
bool storage_mkdir(const char *path);

typedef struct {
    uint32_t total_kb;
    uint32_t used_kb;
    uint32_t writes;          /* successful file writes since boot */
    uint32_t errors;          /* refused / failed writes since boot */
    uint32_t guard_parks;     /* CM55 parks completed (diagnostic) */
} storage_info_t;
bool storage_info(storage_info_t *out);

/* List files in a directory: calls fn(name, size) for each regular file. */
typedef void (*storage_list_fn)(const char *name, uint32_t size, void *ctx);
int storage_list(const char *dir, storage_list_fn fn, void *ctx);

/* mkfs + mount: destroys every file. */
bool storage_format(void);

#endif /* STORAGE_H */
