/*******************************************************************************
 * sensor_hub.c — CM33 sensor task
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 *   every 50 ms : BMI270, BMM350, pots, buttons, LED state
 *   every 1 s   : DPS368, SHT40, heap
 *
 * A sensor that fails to initialise is retried every 10 s, and a sensor that
 * fails 20 reads in a row is re-initialised, so a transient bus fault never
 * removes a sensor for the whole boot.
 ******************************************************************************/
#include "sensor_hub.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <malloc.h>

#include "cybsp.h"
#include "FreeRTOS.h"
#include "task.h"

#include "app_config.h"
#include "app_shared.h"
#include "board_io.h"
#include "i2c_bus.h"
#include "sensors.h"

#define HUB_TASK_STACK      (2048U)
#define HUB_TASK_PRIO       (tskIDLE_PRIORITY + 3U)
#define RETRY_INIT_MS       (10000UL)
#define MAX_FAILS           (20U)

typedef struct {
    const char *name;
    bool      (*init)(void);
    bool        ok;
    uint32_t    fails;
    TickType_t  next_try;
} sensor_slot_t;

enum { S_BMI = 0, S_BMM, S_DPS, S_SHT, S_COUNT };

static sensor_slot_t s_slot[S_COUNT] = {
    [S_BMI] = { "BMI270", bmi270_init, false, 0U, 0U },
    [S_BMM] = { "BMM350", bmm350_init, false, 0U, 0U },
    [S_DPS] = { "DPS368", dps368_init, false, 0U, 0U },
    [S_SHT] = { "SHT40",  sht40_init,  false, 0U, 0U },
};

static volatile bool s_compass_reset;

void sensor_hub_request_compass_reset(void)
{
    s_compass_reset = true;
}

static void slot_service(sensor_slot_t *s)
{
    if (s->ok) {
        return;
    }
    TickType_t now = xTaskGetTickCount();
    if ((int32_t)(now - s->next_try) < 0) {
        return;
    }
    s->ok = s->init();
    s->fails = 0U;
    s->next_try = now + pdMS_TO_TICKS(RETRY_INIT_MS);
    printf("[SENS] %-6s %s\r\n", s->name, s->ok ? "ready" : "not found (retry in 10 s)");
}

static void slot_result(sensor_slot_t *s, bool ok)
{
    if (ok) {
        s->fails = 0U;
    } else if (++s->fails >= MAX_FAILS) {
        printf("[SENS] %s: %lu read errors, re-initialising\r\n", s->name,
               (unsigned long)s->fails);
        s->ok = false;
        s->next_try = 0U;
    }
}

static void hub_task(void *arg)
{
    (void)arg;
    app_shared_t *shm = app_shm();
    shm_cm33_sensors_t d;
    memset(&d, 0, sizeof(d));

    (void)i2c_bus_init();
    (void)board_pots_init();
    compass_reset();

    uint8_t found[16];
    int n = i2c_bus_scan(found, (int)sizeof(found));
    printf("[SENS] I2C 1.8V bus:");
    for (int i = 0; i < n; i++) {
        printf(" 0x%02X", found[i]);
    }
    printf("%s\r\n", (n == 0) ? " (nothing answered)" : "");

    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_slow = 0U;
    float env_t = 0.0f, env_h = 0.0f, p_hpa = 0.0f, p_t = 0.0f;
    uint32_t cycle = 0U;
    bool mag_ok = false;
    bool  env_ok = false, baro_ok = false;

    for (;;) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SENSOR_FAST_PERIOD_MS));

        for (uint32_t i = 0U; i < S_COUNT; i++) {
            slot_service(&s_slot[i]);
        }
        if (s_compass_reset) {
            s_compass_reset = false;
            compass_reset();
        }

        uint32_t valid = 0U;

        /* --- IMU --- */
        if (s_slot[S_BMI].ok) {
            bool ok = bmi270_read(d.acc, d.gyr, &d.imu_temp_c);
            slot_result(&s_slot[S_BMI], ok);
            if (ok) {
                valid |= V33_BMI270;
                /* 50 Hz stream for the motion AI on CM55 */
                shm_imu_ring_t *ring = &shm->imu;
                float *s = ring->s[ring->count % AI_IMU_RING_LEN];
                for (uint32_t k = 0U; k < 3U; k++) {
                    s[k] = d.acc[k];
                    s[3U + k] = d.gyr[k];
                }
                __DMB();
                ring->count++;
                d.pitch_deg = atan2f(-d.acc[0], sqrtf(d.acc[1] * d.acc[1] + d.acc[2] * d.acc[2]))
                              * (180.0f / 3.14159265f);
                d.roll_deg  = atan2f(d.acc[1], d.acc[2]) * (180.0f / 3.14159265f);
            }
        }

        /* --- magnetometer (25 Hz is plenty for a heading) --- */
        cycle++;
        if (!s_slot[S_BMM].ok) {
            mag_ok = false;
        } else if (0U == (cycle & 1U)) {
            mag_ok = bmm350_read(d.mag);
            slot_result(&s_slot[S_BMM], mag_ok);
            if (mag_ok) {
                bool cal = false;
                d.heading_deg = compass_heading(d.mag, &cal);
                d.mag_cal_valid = cal ? 1U : 0U;
            }
        }
        if (mag_ok) {
            valid |= V33_BMM350;              /* the last reading stays valid in between */
        }

        /* --- base board --- */
        if (board_pots_read(d.pot_raw)) {
            valid |= V33_POTS;
        }
        d.btn_sw5 = board_btn_sw5() ? 1U : 0U;
        d.btn_sw6 = board_btn_sw6() ? 1U : 0U;
        valid |= V33_BUTTONS;
        d.led[0] = board_led_get(0U) ? 1U : 0U;
        d.led[1] = board_led_get(1U) ? 1U : 0U;
        d.cam_power = board_cam_power_get() ? 1U : 0U;

        /* --- slow sensors --- */
        TickType_t now = xTaskGetTickCount();
        if ((now - last_slow) >= pdMS_TO_TICKS(SENSOR_SLOW_PERIOD_MS)) {
            last_slow = now;
            if (s_slot[S_DPS].ok) {
                baro_ok = dps368_read(&p_hpa, &p_t);
                slot_result(&s_slot[S_DPS], baro_ok);
            } else {
                baro_ok = false;
            }
            if (s_slot[S_SHT].ok) {
                env_ok = sht40_read(&env_t, &env_h);
                slot_result(&s_slot[S_SHT], env_ok);
            } else {
                env_ok = false;
            }
            struct mallinfo mi = mallinfo();
            d.heap_free = (uint32_t)mi.fordblks;
            if ((0U == d.heap_min_free) || (d.heap_free < d.heap_min_free)) {
                d.heap_min_free = d.heap_free;
            }
        }
        if (baro_ok) {
            valid |= V33_DPS368;
            d.pressure_hpa = p_hpa;
            d.baro_temp_c  = p_t;
            d.altitude_m   = 44330.0f * (1.0f - powf(p_hpa / SEA_LEVEL_PRESSURE_HPA, 0.1903f));
        }
        if (env_ok) {
            valid |= V33_SHT40;
            d.temp_c       = env_t;
            d.humidity_pct = env_h;
        }

        d.valid     = valid;
        d.uptime_ms = (uint32_t)(now * portTICK_PERIOD_MS);
        d.sample_count++;

        shm_publish(&shm->s33, &d, sizeof(d));
    }
}

bool sensor_hub_start(void)
{
    return (pdPASS == xTaskCreate(hub_task, "sensors", HUB_TASK_STACK, NULL, HUB_TASK_PRIO, NULL));
}
