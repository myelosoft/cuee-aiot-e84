/*******************************************************************************
 * time_sync.h — wall-clock time from NTP (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * SNTP client over lwIP sockets: syncs at link-up and every hour, keeps the
 * hardware RTC in UTC (so time() and mbedTLS certificate date checks work),
 * and never lets the clock read earlier than the firmware build time, so TLS
 * still verifies before the first sync.
 ******************************************************************************/
#ifndef TIME_SYNC_H
#define TIME_SYNC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int year, month, day;        /* 2026, 1..12, 1..31 */
    int hour, minute, second;
    int wday;                    /* 0 = Sunday */
} time_local_t;

bool        time_sync_start(void);      /* RTC + clib time(); task */
bool        time_sync_valid(void);      /* synced from NTP at least once */
uint32_t    time_sync_epoch(void);      /* UTC seconds (build time before sync) */
uint32_t    time_sync_age_s(void);      /* seconds since the last sync, 0 = never */
int32_t     time_sync_tz_min(void);     /* minutes east of UTC (Thailand 420) */
const char *time_sync_server(void);
bool        time_sync_local(time_local_t *out);
bool        time_sync_iso_local(char *buf, size_t cap);   /* 2026-12-08T09:30:05+07:00 */

/* NULL server = keep. Returns NULL on success, else a reason. */
const char *time_sync_config(const char *server, int32_t tz_min);

#endif /* TIME_SYNC_H */
