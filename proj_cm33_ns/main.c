/*******************************************************************************
 * main.c — CM33 non-secure core
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 * Own firmware for the TESAIoT Dev Kit (KIT_PSE84_AI SoM + QWA309 base board).
 *
 * This core owns: debug UART, 1.8 V sensor I2C (BMI270, DPS368, SHT40),
 * I3C (BMM350), potentiometers, push buttons, user LEDs, Wi-Fi, web server,
 * MQTT, NTP time, the rules engine and the settings flash (LittleFS).
 * CM55 owns: LCD + touch, the 3.3 V header I2C (CapSense, RGB matrix),
 * radar SPI and the PDM microphone. The two talk through app_shared.h.
 *
 * Boot order
 *   1. cybsp_init(), GPIO safety (P17.5), console
 *   2. clear + publish the shared-memory block
 *   3. mount the settings volume (format on first boot: CM55 not running yet)
 *   4. create tasks, re-apply saved settings
 *   5. arm the XIP guard, enable GFXSS clocks, start CM55, start the scheduler
 ******************************************************************************/
#include <stdio.h>
#include <string.h>
#include <malloc.h>

#include "cybsp.h"
#include "cy_sysclk.h"
#include "FreeRTOS.h"
#include "task.h"

#include "ai_link.h"
#include "modbus.h"
#include "api.h"
#include "app_shared.h"
#include "board_io.h"
#include "console.h"
#include "cmd_router.h"
#include "mqtt_client.h"
#include "net_manager.h"
#include "rules.h"
#include "sensor_hub.h"
#include "settings.h"
#include "storage.h"
#include "time_sync.h"
#include "web_server.h"

#define CM55_BOOT_WAIT_US       (10U)
#define CM55_APP_BOOT_ADDR      (CYMEM_CM33_0_m55_nvm_START + CYBSP_MCUBOOT_HEADER_SIZE)
#define START_CM55              (1)     /* set 0 to run CM33 alone (headless) */

static void shared_memory_init(void)
{
    app_shared_t *shm = app_shm();
    /* The block is ordinary RAM that survives a warm reset, so a stale magic
     * from the previous run must never be mistaken for a fresh one. */
    memset((void *)shm, 0, sizeof(app_shared_t));
    shm->version = APP_SHARED_VERSION;
    __DMB();
    shm->magic = APP_SHARED_MAGIC;
    __DMB();
}

static void gfxss_clocks_enable(void)
{
    Cy_SysClk_PeriGroupSlaveInit(CY_MMIO_GFXSS_GPU_PERI_NR, CY_MMIO_GFXSS_GPU_GROUP_NR,
                                 CY_MMIO_GFXSS_GPU_SLAVE_NR, CY_MMIO_GFXSS_GPU_CLK_HF_NR);
    Cy_SysClk_PeriGroupSlaveInit(CY_MMIO_GFXSS_DC_PERI_NR, CY_MMIO_GFXSS_DC_GROUP_NR,
                                 CY_MMIO_GFXSS_DC_SLAVE_NR, CY_MMIO_GFXSS_DC_CLK_HF_NR);
    Cy_SysClk_PeriGroupSlaveInit(CY_MMIO_GFXSS_MIPIDSI_PERI_NR, CY_MMIO_GFXSS_MIPIDSI_GROUP_NR,
                                 CY_MMIO_GFXSS_MIPIDSI_SLAVE_NR, CY_MMIO_GFXSS_MIPIDSI_CLK_HF_NR);
}

/* One status line every 10 s: proof of life without a debugger (attaching a
 * debugger to a running board halts it). */
static void status_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t last_hb55 = 0U;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(10000));
        app_shared_t *shm = app_shm();
        shm_net_t n;
        shm_mqtt_t m;
        (void)shm_read(&shm->net, &n, sizeof(n));
        (void)shm_read(&shm->mqtt, &m, sizeof(m));
        n.sta_ip[sizeof(n.sta_ip) - 1U] = '\0';
        static const char *const k_mq[] = { "off", "wait-wifi", "connecting", "connected", "retrying" };
        uint32_t hb55 = shm->cm55_heartbeat;
        struct mallinfo mi = mallinfo();
        printf("[HB] t=%lus tasks=%u heap_free=%d sensors=0x%02lx cm55=%s ip=%s mqtt=%s%s\r\n",
               (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ),
               (unsigned)uxTaskGetNumberOfTasks(), mi.fordblks,
               (unsigned long)shm->s33.valid,
               (0U == shm->cm55_ready) ? "starting" : ((hb55 != last_hb55) ? "ok" : "STALLED"),
               ('\0' != n.sta_ip[0]) ? n.sta_ip : "-", k_mq[(m.state < 5U) ? m.state : 0U],
               (0U != n.ap_active) ? " (SoftAP up: http://192.168.10.1/)" : "");
        last_hb55 = hb55;
    }
}

int main(void)
{
    if (CY_RSLT_SUCCESS != cybsp_init()) {
        __disable_irq();
        CY_ASSERT(0);
        for (;;) {
        }
    }

    board_io_init();            /* first: takes P17.5 off its driven-high state */
    __enable_irq();
    (void)console_init();

    printf("\r\n\x1b[2J\x1b[H");
    printf("==============================================================\r\n");
    printf("  %s  v%s\r\n", APP_FW_NAME, APP_FW_VERSION);
    printf("  TESAIoT Dev Kit / KIT_PSE84_AI + QWA309   FreeRTOS %s\r\n", tskKERNEL_VERSION_NUMBER);
    printf("==============================================================\r\n");

    shared_memory_init();
    (void)storage_init();      /* before CM55 runs: a first-boot format needs no guard */

    api_init();
    bool ok = cmd_router_start() && sensor_hub_start() && net_manager_start() && web_server_start() &&
              mqtt_client_start() && settings_start() && time_sync_start() && rules_start() &&
              ai_link_start() && modbus_start();
    if (!ok) {
        printf("[BOOT] task creation failed (heap?)\r\n");
    }
    api_load_saved();          /* MQTT, CA, time zone, rules saved from the web page */
    (void)xTaskCreate(status_task, "status", 768U, NULL, tskIDLE_PRIORITY + 1U, NULL);

#if START_CM55
    storage_guard_arm();       /* from now on every flash write parks CM55 first */
    gfxss_clocks_enable();
    Cy_SysEnableCM55(MXCM55, CM55_APP_BOOT_ADDR, CM55_BOOT_WAIT_US);
    printf("[BOOT] CM55 released\r\n");
#endif

    vTaskStartScheduler();
    CY_ASSERT(0);
    for (;;) {
    }
}

/*----------------------------------------------------------------------------*/
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    printf("FATAL: stack overflow in task '%s'\r\n", name);
    __disable_irq();
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    /* Report and continue: callers handle NULL. */
    printf("WARN: malloc failed\r\n");
}
