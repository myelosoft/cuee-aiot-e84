/*******************************************************************************
 * ai_link.c — CM33 side of the on-board AI
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "ai_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "api.h"
#include "cmd_router.h"
#include "settings.h"
#include "storage.h"

#define BOOT_TASK_STACK   (1024U)
#define BOOT_TASK_PRIO    (tskIDLE_PRIORITY + 1U)
#define ANSWER_MS         (1500U)

static SemaphoreHandle_t s_lock;
static const char *const k_names[AI_SOURCES] = { "motion", "sound", "radar" };
static const uint32_t k_window_ms[AI_SOURCES] = { 2000U, 1000U, 1000U };

int ai_link_src(const char *name)
{
    if (NULL == name) {
        return -1;
    }
    for (uint32_t i = 0U; i < AI_SOURCES; i++) {
        if ((0 == strcmp(name, k_names[i])) || ((name[0] == (char)('0' + i)) && ('\0' == name[1]))) {
            return (int)i;
        }
    }
    return -1;
}

const char *ai_link_src_name(uint32_t src)
{
    return (src < AI_SOURCES) ? k_names[src] : "?";
}

bool ai_link_lock(uint32_t wait_ms)
{
    return (NULL != s_lock) && (pdTRUE == xSemaphoreTake(s_lock, pdMS_TO_TICKS(wait_ms)));
}

void ai_link_unlock(void)
{
    (void)xSemaphoreGive(s_lock);
}

bool ai_link_state(shm_ai_t *out)
{
    return shm_read(&app_shm()->ai, out, sizeof(*out));
}

static bool cm55_ai_alive(void)
{
    shm_ai_t a;
    return (0U != app_shm()->cm55_ready) && ai_link_state(&a) && (0U != a.alive);
}

/* Send a command and wait for CM55 to answer through shm.ai.xb_* */
static bool ask(uint16_t id, uint32_t src, int32_t arg, uint32_t wait_ms, shm_ai_t *ans, char *err, size_t cap)
{
    shm_ai_t a;
    if (!cm55_ai_alive() || !ai_link_state(&a)) {
        (void)snprintf(err, cap, "CM55 AI not running");
        return false;
    }
    uint32_t before = a.xb_done;
    if (!cmd_to_cm55(id, (uint16_t)src, arg, NULL)) {
        (void)snprintf(err, cap, "CM55 command queue full");
        return false;
    }
    TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(wait_ms);
    while ((int32_t)(xTaskGetTickCount() - end) < 0) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (ai_link_state(&a) && (a.xb_done != before)) {
            a.xb_msg[sizeof(a.xb_msg) - 1U] = '\0';
            *ans = a;
            if (0 != a.xb_status) {
                (void)snprintf(err, cap, "%s", a.xb_msg);
                return false;
            }
            return true;
        }
    }
    (void)snprintf(err, cap, "CM55 did not answer");
    return false;
}

bool ai_link_capture(uint32_t src, uint32_t *len, char *err, size_t cap)
{
    shm_ai_t a;
    if (src >= AI_SOURCES) {
        (void)snprintf(err, cap, "unknown source");
        return false;
    }
    if (!ask(CMD_AI_CAPTURE, src, 0, k_window_ms[src] + 2500U, &a, err, cap)) {
        return false;
    }
    *len = a.xb_len;
    return true;
}

static void path_of(uint32_t src, char *out, size_t cap)
{
    (void)snprintf(out, cap, "/cuee/ai_%s.cai", k_names[src]);
}

bool ai_link_load(uint32_t src, uint32_t len, bool save, char *err, size_t cap)
{
    shm_ai_t a;
    if ((src >= AI_SOURCES) || (0U == len) || (len > AI_XBUF_SIZE)) {
        (void)snprintf(err, cap, "bad source or size");
        return false;
    }
    if (!ask(CMD_AI_LOAD, src, (int32_t)len, ANSWER_MS, &a, err, cap)) {
        return false;
    }
    if (save) {
        char path[32];
        path_of(src, path, sizeof(path));
        if (!storage_write(path, ai_xbuf(), len)) {
            (void)snprintf(err, cap, "running, but not saved to flash");
            return false;
        }
        /* a new model starts with its own threshold */
        char k[12];
        (void)snprintf(k, sizeof(k), "ai_thr_%lu", (unsigned long)src);
        (void)settings_erase(k);
    }
    return true;
}

bool ai_link_unload(uint32_t src)
{
    if (src >= AI_SOURCES) {
        return false;
    }
    char path[32];
    path_of(src, path, sizeof(path));
    (void)storage_remove(path);
    return cmd_to_cm55(CMD_AI_UNLOAD, (uint16_t)src, 0, NULL);
}

bool ai_link_threshold(uint32_t src, uint32_t percent)
{
    if ((src >= AI_SOURCES) || (percent > 100U)) {
        return false;
    }
    char k[12], v[8];
    (void)snprintf(k, sizeof(k), "ai_thr_%lu", (unsigned long)src);
    int n = snprintf(v, sizeof(v), "%lu", (unsigned long)percent);
    (void)settings_put(k, v, (size_t)n);
    return cmd_to_cm55(CMD_AI_THRESH, (uint16_t)src, (int32_t)percent, NULL);
}

/* Boot: load the saved models once CM55's AI task is up. */
static void boot_task(void *arg)
{
    (void)arg;
    for (uint32_t i = 0U; (i < 300U) && !cm55_ai_alive(); i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (cm55_ai_alive() && storage_ready() && ai_link_lock(5000U)) {
        for (uint32_t s = 0U; s < AI_SOURCES; s++) {
            char path[32], err[48];
            path_of(s, path, sizeof(path));
            int n = storage_read(path, ai_xbuf(), AI_XBUF_SIZE);
            if (n <= 0) {
                continue;
            }
            bool ok = ai_link_load(s, (uint32_t)n, false, err, sizeof(err));
            printf("[AI] %s model from flash: %s\r\n", k_names[s], ok ? "running" : err);
            char k[12], v[8];
            (void)snprintf(k, sizeof(k), "ai_thr_%lu", (unsigned long)s);
            if (ok && (settings_get(k, v, sizeof(v)) > 0)) {
                (void)cmd_to_cm55(CMD_AI_THRESH, (uint16_t)s, (int32_t)strtol(v, NULL, 10), NULL);
            }
        }
        ai_link_unlock();
    }
    vTaskDelete(NULL);
}

bool ai_link_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    return (NULL != s_lock) &&
           (pdPASS == xTaskCreate(boot_task, "aiboot", BOOT_TASK_STACK, NULL, BOOT_TASK_PRIO, NULL));
}
