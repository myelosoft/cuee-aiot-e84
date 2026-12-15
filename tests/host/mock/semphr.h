#pragma once
#include "FreeRTOS.h"
typedef void* SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void){ static int x; return &x; }
extern void (*g_take_hook)(void);      /* tests: runs a fake task while someone waits */
static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t){(void)s; if (t && g_take_hook) g_take_hook(); return 1;}
static inline SemaphoreHandle_t xSemaphoreCreateBinary(void){ static int y; return &y; }
static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}
