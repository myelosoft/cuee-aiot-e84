#pragma once
#include <string.h>
#include "FreeRTOS.h"
typedef struct { uint8_t buf[16][128]; uint32_t sz, n, h, t; } mockq_t;
typedef mockq_t *QueueHandle_t;
static inline QueueHandle_t xQueueCreate(uint32_t len, uint32_t sz){ static mockq_t q; (void)len; q.sz = sz; return &q; }
static inline BaseType_t xQueueSend(QueueHandle_t q, const void *p, TickType_t t){ (void)t; if (q->n >= 16) return 0; memcpy(q->buf[q->h++ % 16], p, q->sz); q->n++; return 1; }
static inline BaseType_t xQueueReceive(QueueHandle_t q, void *p, TickType_t t){ (void)t; if (!q->n) return 0; memcpy(p, q->buf[q->t++ % 16], q->sz); q->n--; return 1; }
