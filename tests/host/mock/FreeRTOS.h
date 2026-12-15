#pragma once
#include <stdint.h>
#include <stddef.h>
typedef uint32_t TickType_t; typedef long BaseType_t; typedef unsigned long UBaseType_t; typedef void* TaskHandle_t;
#define configTICK_RATE_HZ 1000
#define portTICK_PERIOD_MS 1
#define portMAX_DELAY 0xFFFFFFFFu
#define pdMS_TO_TICKS(x) (x)
#define pdPASS 1
#define pdTRUE 1
#define pdFALSE 0
#define tskIDLE_PRIORITY 0
#define taskENTER_CRITICAL() do{}while(0)
#define taskEXIT_CRITICAL() do{}while(0)
#define taskSCHEDULER_RUNNING 2
extern TickType_t g_ticks;
extern void (*g_delay_hook)(void);   /* tests: runs on every vTaskDelay (a fake CM55) */
static inline TickType_t xTaskGetTickCount(void){ return g_ticks; }
static inline void vTaskDelay(TickType_t t){ g_ticks += t; if (g_delay_hook) g_delay_hook(); }
static inline void vTaskDelete(TaskHandle_t h){ (void)h; }
static inline void vTaskDelayUntil(TickType_t*l,TickType_t t){ *l+=t; g_ticks=*l; }
static inline BaseType_t xTaskCreate(void(*f)(void*),const char*n,uint32_t s,void*a,uint32_t p,TaskHandle_t*h){(void)f;(void)n;(void)s;(void)a;(void)p;if(h)*h=(void*)1;return 1;}
static inline uint32_t ulTaskNotifyTake(BaseType_t c,TickType_t t){(void)c;(void)t;return 0;}
static inline BaseType_t xTaskNotifyGive(TaskHandle_t h){(void)h;return 1;}
static inline BaseType_t xTaskGetSchedulerState(void){return taskSCHEDULER_RUNNING;}
