/*******************************************************************************
 * cmd_router.c — command exchange with CM55 (CM33 side)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "cmd_router.h"

#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "board_io.h"
#include "mqtt_client.h"
#include "net_manager.h"
#include "sensor_hub.h"

#define ROUTER_TASK_STACK   (1024U)
#define ROUTER_TASK_PRIO    (tskIDLE_PRIORITY + 2U)
#define ROUTER_POLL_MS      (20U)

static SemaphoreHandle_t s_tx_lock;

bool cmd_to_cm55(uint16_t id, uint16_t arg0, int32_t arg1, const char *text)
{
    app_cmd_t c;
    memset(&c, 0, sizeof(c));
    c.id   = id;
    c.arg0 = arg0;
    c.arg1 = arg1;
    if (NULL != text) {
        (void)strncpy(c.text, text, sizeof(c.text) - 1U);
        /* never hand the LCD half a UTF-8 character (Thai = 3 bytes each) */
        size_t n = strlen(c.text);
        size_t i = n;
        while ((i > 0U) && (0x80U == ((unsigned char)c.text[i - 1U] & 0xC0U))) {
            i--;
        }
        if (i > 0U) {
            unsigned char lead = (unsigned char)c.text[i - 1U];
            size_t need = (lead >= 0xF0U) ? 4U : (lead >= 0xE0U) ? 3U : (lead >= 0xC0U) ? 2U : 1U;
            if ((n - (i - 1U)) < need) {
                c.text[i - 1U] = '\0';
            }
        }
    }
    if ((NULL == s_tx_lock) || (pdTRUE != xSemaphoreTake(s_tx_lock, pdMS_TO_TICKS(50)))) {
        return false;
    }
    bool ok = app_cmdq_push(&app_shm()->to_cm55, &c);
    (void)xSemaphoreGive(s_tx_lock);
    return ok;
}

void cmd_execute(const app_cmd_t *c)
{
    switch ((app_cmd_id_t)c->id) {
    case CMD_LED_SET:
        board_led_set(c->arg0, 0 != c->arg1);
        break;
    case CMD_LED_TOGGLE:
        board_led_toggle(c->arg0);
        break;
    case CMD_MAG_CAL_RESET:
        sensor_hub_request_compass_reset();
        break;
    case CMD_WIFI_SCAN:
        (void)net_request_scan();
        break;
    case CMD_WIFI_JOIN: {
        shm_wifi_join_t j;
        if (shm_read(&app_shm()->wifi_join, &j, sizeof(j))) {
            j.ssid[sizeof(j.ssid) - 1U] = '\0';
            j.password[sizeof(j.password) - 1U] = '\0';
            if (!net_request_join(j.ssid, j.password)) {
                printf("[CMD] join request rejected\r\n");
            }
        }
        break;
    }
    case CMD_WIFI_AP_TOGGLE:
        (void)net_request_ap(0 != c->arg1);
        break;
    case CMD_CAM_POWER:
        if ((0 != c->arg1) && board_rs485_claimed()) {
            /* P17.5/P17.7 drive the RS-485 transceiver: no camera now */
            (void)cmd_to_cm55(CMD_VIS_ENABLE, 0U, 0, NULL);
            (void)cmd_to_cm55(CMD_UI_TOAST, 0U, 0, "Modbus/RS-485 ใช้ขากล้องอยู่ ปิด Modbus ก่อน");
            printf("[CMD] camera refused: RS-485 is open\r\n");
            break;
        }
        board_cam_power(0 != c->arg1);
        printf("[CMD] camera power %s\r\n", (0 != c->arg1) ? "on" : "off");
        break;
    case CMD_MQTT_ENABLE:
        mqtt_request_enable(0 != c->arg1);
        break;
    default:
        /* Anything addressed to CM55 is forwarded. */
        if (c->id >= (uint16_t)CMD_RGB_CLEAR) {
            (void)cmd_to_cm55(c->id, c->arg0, c->arg1, c->text);
        }
        break;
    }
}

static void router_task(void *arg)
{
    (void)arg;
    app_cmd_t c;
    for (;;) {
        while (app_cmdq_pop(&app_shm()->to_cm33, &c)) {
            cmd_execute(&c);
        }
        app_shm()->cm33_heartbeat++;
        vTaskDelay(pdMS_TO_TICKS(ROUTER_POLL_MS));
    }
}

bool cmd_router_start(void)
{
    s_tx_lock = xSemaphoreCreateMutex();
    if (NULL == s_tx_lock) {
        return false;
    }
    return (pdPASS == xTaskCreate(router_task, "cmd", ROUTER_TASK_STACK, NULL,
                                  ROUTER_TASK_PRIO, NULL));
}
