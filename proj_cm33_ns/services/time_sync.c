/*******************************************************************************
 * time_sync.c — wall-clock time from NTP (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "time_sync.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "FreeRTOS.h"
#include "task.h"

#include "cy_rtc.h"
#include "cy_time.h"
#include "mtb_hal_rtc.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"

#include "app_config.h"
#include "app_shared.h"
#include "net_manager.h"

#ifndef TIME_NTP_SERVER
#define TIME_NTP_SERVER     "pool.ntp.org"
#endif
#ifndef TIME_TZ_MIN
#define TIME_TZ_MIN         (420)            /* UTC+7, Thailand */
#endif

#define NTP_PORT            (123U)
#define NTP_UNIX_DELTA      (2208988800UL)   /* 1900 -> 1970 */
#define RESYNC_S            (3600U)
#define RETRY_S             (30U)
#define TASK_STACK          (1024U)
#define TASK_PRIO           (tskIDLE_PRIORITY + 1U)

static mtb_hal_rtc_t     s_rtc;
static char              s_server[64] = TIME_NTP_SERVER;
static volatile int32_t  s_tz = TIME_TZ_MIN;
static volatile uint32_t s_base_epoch;       /* epoch at s_base_tick */
static volatile TickType_t s_base_tick;
static volatile bool     s_valid;
static volatile bool     s_resync;           /* config changed: sync now */
static uint32_t          s_build_epoch;

/*----------------------------------------------------------------------------*/
static uint32_t build_epoch(void)
{
    static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__;               /* "Dec  8 2026" */
    const char *t = __TIME__;               /* "09:30:05" */
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    const char *m = strstr(mon, (char[4]){ d[0], d[1], d[2], '\0' });
    tm.tm_mon = (NULL != m) ? (int)((m - mon) / 3) : 0;
    tm.tm_mday = ((d[4] == ' ') ? 0 : (d[4] - '0') * 10) + (d[5] - '0');
    tm.tm_year = ((d[7] - '0') * 1000 + (d[8] - '0') * 100 + (d[9] - '0') * 10 + (d[10] - '0')) - 1900;
    tm.tm_hour = (t[0] - '0') * 10 + (t[1] - '0');
    tm.tm_min = (t[3] - '0') * 10 + (t[4] - '0');
    tm.tm_sec = (t[6] - '0') * 10 + (t[7] - '0');
    time_t e = mktime(&tm);                 /* TZ unset: treated as UTC */
    return (e > 86400) ? (uint32_t)(e - 86400) : 0U;   /* a day of margin for the build's time zone */
}

static void rtc_set_epoch(uint32_t epoch)
{
    time_t e = (time_t)epoch;
    struct tm tm;
    if (NULL != gmtime_r(&e, &tm)) {
        (void)mtb_hal_rtc_write(&s_rtc, &tm);
    }
}

static uint32_t rtc_epoch(void)
{
    struct tm tm;
    if (CY_RSLT_SUCCESS != mtb_hal_rtc_read(&s_rtc, &tm)) {
        return 0U;
    }
    time_t e = mktime(&tm);
    return (e > 0) ? (uint32_t)e : 0U;
}

static void set_base(uint32_t epoch)
{
    taskENTER_CRITICAL();
    s_base_epoch = epoch;
    s_base_tick = xTaskGetTickCount();
    taskEXIT_CRITICAL();
}

/*----------------------------------------------------------------------------*/
uint32_t time_sync_epoch(void)
{
    taskENTER_CRITICAL();
    uint32_t e = s_base_epoch;
    TickType_t t0 = s_base_tick;
    taskEXIT_CRITICAL();
    return e + (uint32_t)((xTaskGetTickCount() - t0) / configTICK_RATE_HZ);
}

bool time_sync_valid(void)
{
    return s_valid;
}

static volatile TickType_t s_sync_tick;

uint32_t time_sync_age_s(void)
{
    return s_valid ? (uint32_t)((xTaskGetTickCount() - s_sync_tick) / configTICK_RATE_HZ) : 0U;
}

int32_t time_sync_tz_min(void)
{
    return s_tz;
}

const char *time_sync_server(void)
{
    return s_server;
}

const char *time_sync_config(const char *server, int32_t tz_min)
{
    if ((tz_min < -720) || (tz_min > 840)) {
        return "tz -720..840 minutes";
    }
    if (NULL != server) {
        size_t l = strlen(server);
        if ((0U == l) || (l >= sizeof(s_server)) || (NULL != strchr(server, ' '))) {
            return "server: host name without spaces";
        }
        taskENTER_CRITICAL();
        memcpy(s_server, server, l + 1U);
        taskEXIT_CRITICAL();
    }
    s_tz = tz_min;
    s_resync = true;
    return NULL;
}

bool time_sync_local(time_local_t *out)
{
    time_t e = (time_t)time_sync_epoch() + ((time_t)s_tz * 60);
    struct tm tm;
    if (NULL == gmtime_r(&e, &tm)) {
        return false;
    }
    out->year = tm.tm_year + 1900;
    out->month = tm.tm_mon + 1;
    out->day = tm.tm_mday;
    out->hour = tm.tm_hour;
    out->minute = tm.tm_min;
    out->second = tm.tm_sec;
    out->wday = tm.tm_wday;
    return true;
}

bool time_sync_iso_local(char *buf, size_t cap)
{
    time_local_t l;
    if (!time_sync_local(&l)) {
        return false;
    }
    int32_t tz = s_tz;
    int32_t a = (tz < 0) ? -tz : tz;
    int n = snprintf(buf, cap, "%04d-%02d-%02dT%02d:%02d:%02d%c%02ld:%02ld", l.year, l.month, l.day,
                     l.hour, l.minute, l.second, (tz < 0) ? '-' : '+', (long)(a / 60), (long)(a % 60));
    return (n > 0) && ((size_t)n < cap);
}

/*----------------------------------------------------------------------------*/
static bool router_up(void)
{
    shm_net_t n;
    return net_stack_ready() && shm_read(&app_shm()->net, &n, sizeof(n)) &&
           (NET_STATE_CONNECTED == n.state);
}

static bool ntp_query(uint32_t *epoch)
{
    char host[64];
    taskENTER_CRITICAL();
    memcpy(host, s_server, sizeof(host));
    taskEXIT_CRITICAL();

    struct hostent *he = lwip_gethostbyname(host);
    if ((NULL == he) || (NULL == he->h_addr_list[0])) {
        printf("[NTP] cannot resolve %s\r\n", host);
        return false;
    }
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = lwip_htons(NTP_PORT);
    memcpy(&sa.sin_addr, he->h_addr_list[0], sizeof(sa.sin_addr));

    int fd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return false;
    }
    struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
    (void)lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    uint8_t pkt[48];
    bool ok = false;
    for (uint32_t attempt = 0U; (attempt < 3U) && !ok; attempt++) {
        memset(pkt, 0, sizeof(pkt));
        pkt[0] = 0x23;                                  /* LI 0, version 4, client */
        TickType_t t0 = xTaskGetTickCount();
        if (lwip_sendto(fd, pkt, sizeof(pkt), 0, (struct sockaddr *)&sa, sizeof(sa)) != (int)sizeof(pkt)) {
            continue;
        }
        int n = lwip_recv(fd, pkt, sizeof(pkt), 0);
        TickType_t rtt = xTaskGetTickCount() - t0;
        uint8_t mode = pkt[0] & 0x07U;
        uint8_t stratum = pkt[1];
        if ((n < 48) || (mode != 4U) || (0U == stratum) || (stratum > 15U)) {
            continue;                                   /* not a server reply / kiss-of-death */
        }
        uint32_t secs = ((uint32_t)pkt[40] << 24) | ((uint32_t)pkt[41] << 16) |
                        ((uint32_t)pkt[42] << 8) | (uint32_t)pkt[43];
        uint32_t frac_ms = (uint32_t)((((uint64_t)pkt[44] << 24) | ((uint32_t)pkt[45] << 16) |
                                       ((uint32_t)pkt[46] << 8) | pkt[47]) * 1000ULL >> 32);
        uint32_t half_rtt_ms = (uint32_t)(rtt * portTICK_PERIOD_MS) / 2U;
        *epoch = (secs - NTP_UNIX_DELTA) + ((frac_ms + half_rtt_ms) >= 500U ? 1U : 0U);
        ok = (*epoch > s_build_epoch);
    }
    (void)lwip_close(fd);
    return ok;
}

static void time_task(void *arg)
{
    (void)arg;
    uint32_t wait_s = 0U;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (s_resync) {
            s_resync = false;
            wait_s = 0U;
        }
        if (wait_s > 0U) {
            wait_s--;
            continue;
        }
        if (!router_up()) {
            continue;
        }
        uint32_t e;
        if (ntp_query(&e)) {
            bool first = !s_valid;
            set_base(e);
            s_sync_tick = xTaskGetTickCount();
            s_valid = true;
            rtc_set_epoch(e);
            if (first) {
                char iso[32];
                (void)time_sync_iso_local(iso, sizeof(iso));
                printf("[NTP] time %s (from %s)\r\n", iso, s_server);
            }
            wait_s = RESYNC_S;
        } else {
            wait_s = RETRY_S;
        }
    }
}

bool time_sync_start(void)
{
    static const mtb_hal_rtc_configurator_t cfg = { 0 };
    (void)mtb_hal_rtc_setup(&s_rtc, &cfg);
    mtb_clib_support_init(&s_rtc);              /* time() reads this RTC (UTC) */

    s_build_epoch = build_epoch();
    uint32_t r = rtc_epoch();
    if (r < s_build_epoch) {
        /* Cold RTC: start from the build time, a lower bound that keeps TLS
         * certificate date checks meaningful until the first NTP answer. */
        rtc_set_epoch(s_build_epoch);
        r = s_build_epoch;
    }
    set_base(r);
    return pdPASS == xTaskCreate(time_task, "ntp", TASK_STACK, NULL, TASK_PRIO, NULL);
}
