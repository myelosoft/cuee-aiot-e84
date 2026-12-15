/*******************************************************************************
 * settings.c — saved settings (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "storage.h"

#define SLOTS          (8U)
#define NAME_MAX       (16U)
#define DEBOUNCE_MS    (500U)
#define TASK_STACK     (1024U)       /* words: LittleFS + path buffers */
#define TASK_PRIO      (tskIDLE_PRIORITY + 1U)

typedef struct {
    char     name[NAME_MAX];
    char    *data;                   /* NULL with del = delete */
    size_t   len;
    bool     del;
    bool     used;
    uint32_t due_ms;
} slot_t;

static slot_t            s_slot[SLOTS];
static SemaphoreHandle_t s_lock;
static TaskHandle_t      s_task;

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static bool name_ok(const char *n)
{
    size_t l = strlen(n);
    if ((0U == l) || (l >= NAME_MAX)) {
        return false;
    }
    for (size_t i = 0U; i < l; i++) {
        char c = n[i];
        if (!(((c >= 'a') && (c <= 'z')) || ((c >= '0') && (c <= '9')) || ('_' == c))) {
            return false;
        }
    }
    return true;
}

static void path_of(const char *name, char *out, size_t cap)
{
    (void)snprintf(out, cap, "/cuee/%s.cfg", name);
}

int settings_get(const char *name, char *buf, size_t cap)
{
    if (!name_ok(name) || (cap < 2U)) {
        return -1;
    }
    /* a queued change is newer than the file */
    if (NULL != s_lock) {
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
        for (uint32_t i = 0U; i < SLOTS; i++) {
            if (s_slot[i].used && (0 == strcmp(s_slot[i].name, name))) {
                int r = -1;
                if (!s_slot[i].del) {
                    size_t n = (s_slot[i].len < (cap - 1U)) ? s_slot[i].len : (cap - 1U);
                    memcpy(buf, s_slot[i].data, n);
                    buf[n] = '\0';
                    r = (int)n;
                }
                (void)xSemaphoreGive(s_lock);
                return r;
            }
        }
        (void)xSemaphoreGive(s_lock);
    }
    char path[40];
    path_of(name, path, sizeof(path));
    int n = storage_read(path, buf, cap - 1U);
    if (n >= 0) {
        buf[n] = '\0';
    }
    return n;
}

bool settings_put(const char *name, const char *data, size_t len)
{
    if (!name_ok(name) || (len > SETTINGS_MAX_LEN) || (NULL == s_lock)) {
        return false;
    }
    char *copy = NULL;
    if (NULL != data) {
        copy = malloc(len + 1U);
        if (NULL == copy) {
            return false;
        }
        memcpy(copy, data, len);
        copy[len] = '\0';
    }
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    slot_t *s = NULL;
    for (uint32_t i = 0U; (i < SLOTS) && (NULL == s); i++) {
        if (s_slot[i].used && (0 == strcmp(s_slot[i].name, name))) {
            s = &s_slot[i];
        }
    }
    for (uint32_t i = 0U; (i < SLOTS) && (NULL == s); i++) {
        if (!s_slot[i].used) {
            s = &s_slot[i];
        }
    }
    bool ok = (NULL != s);
    if (ok) {
        free(s->data);
        (void)snprintf(s->name, sizeof(s->name), "%s", name);
        s->data = copy;
        s->len = (NULL != copy) ? len : 0U;
        s->del = (NULL == copy);
        s->used = true;
        s->due_ms = now_ms() + DEBOUNCE_MS;
    } else {
        free(copy);
    }
    (void)xSemaphoreGive(s_lock);
    if (ok && (NULL != s_task)) {
        xTaskNotifyGive(s_task);
    }
    return ok;
}

bool settings_erase(const char *name)
{
    return settings_put(name, NULL, 0U);
}

static void erase_one(const char *name, uint32_t size, void *ctx)
{
    (void)size;
    (void)ctx;
    char base[NAME_MAX + 8U];
    size_t l = strlen(name);
    if ((l > 4U) && (l < sizeof(base)) && (0 == strcmp(&name[l - 4U], ".cfg"))) {
        memcpy(base, name, l - 4U);
        base[l - 4U] = '\0';
        (void)settings_erase(base);
    }
}

bool settings_erase_all(void)
{
    return storage_list("/cuee", erase_one, NULL) >= 0;
}

uint32_t settings_pending(void)
{
    uint32_t n = 0U;
    if (NULL != s_lock) {
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
        for (uint32_t i = 0U; i < SLOTS; i++) {
            n += s_slot[i].used ? 1U : 0U;
        }
        (void)xSemaphoreGive(s_lock);
    }
    return n;
}

/* Write every slot that is due. Returns a back-off in ms (0 = all fine). */
static uint32_t flush_due(void)
{
    uint32_t backoff_ms = 0U;
    for (uint32_t i = 0U; i < SLOTS; i++) {
        char name[NAME_MAX];
        char *data;
        size_t len;
        bool del;
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
        bool due = s_slot[i].used && ((int32_t)(now_ms() - s_slot[i].due_ms) >= 0);
        if (!due) {
            (void)xSemaphoreGive(s_lock);
            continue;
        }
        /* take ownership; a newer put during the write re-arms the slot */
        memcpy(name, s_slot[i].name, sizeof(name));
        data = s_slot[i].data;
        len = s_slot[i].len;
        del = s_slot[i].del;
        s_slot[i].data = NULL;
        s_slot[i].used = false;
        (void)xSemaphoreGive(s_lock);

        char path[40];
        path_of(name, path, sizeof(path));
        bool ok = del ? storage_remove(path) : storage_write(path, data, len);
        if (ok) {
            printf("[CFG] %s %s\r\n", del ? "deleted" : "saved", name);
            free(data);
        } else {
            /* XIP guard refused (CM55 busy) or flash error: put it back */
            printf("[CFG] save %s failed, retrying\r\n", name);
            (void)xSemaphoreTake(s_lock, portMAX_DELAY);
            bool newer = false;
            slot_t *f = NULL;
            for (uint32_t k = 0U; k < SLOTS; k++) {
                if (s_slot[k].used && (0 == strcmp(s_slot[k].name, name))) {
                    newer = true;             /* a newer put supersedes it */
                } else if (!s_slot[k].used && (NULL == f)) {
                    f = &s_slot[k];
                }
            }
            if (!newer && (NULL != f)) {
                (void)snprintf(f->name, sizeof(f->name), "%s", name);
                f->data = data;
                f->len = len;
                f->del = del;
                f->used = true;
                f->due_ms = now_ms() + 2000U;
                data = NULL;
            }
            (void)xSemaphoreGive(s_lock);
            free(data);
            backoff_ms = 1000U;
        }
    }
    return backoff_ms;
}

static void settings_task(void *arg)
{
    (void)arg;
    uint32_t backoff_ms = 0U;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250));
        if (backoff_ms > 0U) {
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
        }
        backoff_ms = flush_due();
    }
}

bool settings_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (NULL == s_lock) {
        return false;
    }
    return pdPASS == xTaskCreate(settings_task, "cfg", TASK_STACK, NULL, TASK_PRIO, &s_task);
}
