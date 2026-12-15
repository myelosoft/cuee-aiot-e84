/*******************************************************************************
 * main.c — CM55 core
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * This core owns the 4.3" LCD + touch (LVGL 9), the 3.3 V header I2C bus
 * (CapSense controller, RGB matrix), the BGT60TR13C radar and the PDM
 * microphone. It is also where Edge AI goes next (Ethos-U55 NPU, Helium):
 * radar_latest_chirp() and mic_latest_frame() already hand out raw data.
 *
 * CM55 has no console: CM33 owns the UART. Progress and faults are visible
 * through shared memory (web page "CM55" pill) and the two user LEDs:
 *   LED1 fast blink        = cybsp_init() failed
 *   LED2 fast blink        = could not create the GFX task
 *   LED1+LED2, 1 blink     = stack overflow in a CM55 task
 *   LED1+LED2, 2 blinks    = CM55 heap exhausted
 ******************************************************************************/
#include "ai_engine.h"
#include "cybsp.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lvgl.h"

#include "app_shared.h"
#include "app_core.h"
#include "display.h"
#include "mic.h"
#include "radar.h"
#include "ui.h"
#include "vision.h"
#include "xip_guard.h"

#define GFX_TASK_STACK      (configMINIMAL_STACK_SIZE * 16U)   /* 32 KB */
#define GFX_TASK_PRIO       (configMAX_PRIORITIES - 1)
#define SHM_WAIT_MS         (3000U)

static void ui_page_hook(uint8_t page)
{
    ui_show_page(page);
}

static void ui_toast_hook(const char *text)
{
    ui_toast(text);
}

static void core_timer_cb(lv_timer_t *t)
{
    (void)t;
    app_core_tick();
}

static void gfx_task(void *arg)
{
    (void)arg;

    /* CM33 publishes the shared block before it releases this core; the
     * wait only covers a debugger session that starts CM55 by itself. */
    for (uint32_t t = 0U; (t < SHM_WAIT_MS) && !app_shm_valid(); t += 10U) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    (void)display_bus_init();
    bool disp = display_init();

    /* Radar and microphone start after the panel bring-up, so their
     * interrupts and SPI traffic do not compete with it. */
    (void)radar_start();
    (void)mic_start();
    (void)ai_start();                   /* motion / sound / radar models (AI Studio) */
    app_core_ui_hooks_t hooks = {
        .on_page  = disp ? ui_page_hook : NULL,
        .on_toast = disp ? ui_toast_hook : NULL,
    };
    app_core_init(&hooks);
    (void)vision_init();                /* idle until someone presses Start */
    app_shm()->cm55_ready = 1U;

    if (disp) {
        ui_create();
        (void)lv_timer_create(core_timer_cb, APP_CORE_TICK_MS, NULL);
        xip_guard_cm55_init();          /* CM33 may now write the settings flash */
        for (;;) {
            uint32_t next = lv_timer_handler();
            /* Between frames: the GPU is idle and nothing renders from flash. */
            xip_guard_cm55_poll();
            if (next < 2U) {
                next = 2U;
            } else if (next > 33U) {
                next = 33U;
            }
            vTaskDelay(pdMS_TO_TICKS(next));
        }
    }

    /* Headless: panel missing or failed. Everything except the LCD still
     * works and stays reachable from the web dashboard. */
    TickType_t last = xTaskGetTickCount();
    xip_guard_cm55_init();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(APP_CORE_TICK_MS));
        xip_guard_cm55_poll();
        app_core_tick();
    }
}

int main(void)
{
    if (CY_RSLT_SUCCESS != cybsp_init()) {
        for (;;) {
            Cy_GPIO_Inv(CYBSP_USER_LED1_PORT, CYBSP_USER_LED1_PIN);
            Cy_SysLib_Delay(50U);
        }
    }
    __enable_irq();

    if (pdPASS != xTaskCreate(gfx_task, "gfx", GFX_TASK_STACK, NULL, GFX_TASK_PRIO, NULL)) {
        for (;;) {
            Cy_GPIO_Inv(CYBSP_USER_LED2_PORT, CYBSP_USER_LED2_PIN);
            Cy_SysLib_Delay(50U);
        }
    }
    vTaskStartScheduler();
    for (;;) {
    }
}

/*----------------------------------------------------------------------------*/
static void fault_blink(uint32_t count)
{
    __disable_irq();
    for (;;) {
        for (uint32_t i = 0U; i < count; i++) {
            Cy_GPIO_Write(CYBSP_USER_LED1_PORT, CYBSP_USER_LED1_PIN, 1U);
            Cy_GPIO_Write(CYBSP_USER_LED2_PORT, CYBSP_USER_LED2_PIN, 1U);
            Cy_SysLib_Delay(150U);
            Cy_GPIO_Write(CYBSP_USER_LED1_PORT, CYBSP_USER_LED1_PIN, 0U);
            Cy_GPIO_Write(CYBSP_USER_LED2_PORT, CYBSP_USER_LED2_PIN, 0U);
            Cy_SysLib_Delay(150U);
        }
        Cy_SysLib_Delay(1000U);
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fault_blink(1U);                    /* 1 blink: stack overflow on CM55 */
}

void vApplicationMallocFailedHook(void)
{
    fault_blink(2U);                    /* 2 blinks: out of heap on CM55   */
}
