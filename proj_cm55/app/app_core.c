/*******************************************************************************
 * app_core.c — CM55 application glue (GFX task only)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "app_core.h"

#include <math.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

#include "ai_engine.h"
#include "baseboard.h"
#include "display.h"
#include "mic.h"
#include "radar.h"
#include "vision.h"

#define RGB_ANIM_DIV       (2U)           /* animate every 2 ticks = 100 ms */

static app_core_ui_hooks_t s_hooks;
static uint8_t  s_rgb_mode = RGB_MODE_LEVEL;
static uint8_t  s_rgb_color = 2U;
static uint8_t  s_page;
static uint32_t s_tick;
static uint32_t s_last_hb33, s_hb33_stuck;

static shm_cm33_sensors_t s_s33;
static shm_net_t          s_net;
static shm_wifi_scan_t    s_scan;
static shm_cm55_sensors_t s_s55;
static shm_mqtt_t         s_mqtt;

/*----------------------------------------------------------------------------*/
bool app_core_to_cm33(uint16_t id, uint16_t arg0, int32_t arg1)
{
    app_cmd_t c;
    memset(&c, 0, sizeof(c));
    c.id = id;
    c.arg0 = arg0;
    c.arg1 = arg1;
    return app_cmdq_push(&app_shm()->to_cm33, &c);     /* GFX task is the only producer */
}

bool app_core_wifi_join(const char *ssid, const char *password)
{
    app_shared_t *shm = app_shm();
    if ((NULL == ssid) || ('\0' == ssid[0])) {
        return false;
    }
    shm_write_begin(&shm->wifi_join.seq);
    memset(shm->wifi_join.ssid, 0, sizeof(shm->wifi_join.ssid));
    memset(shm->wifi_join.password, 0, sizeof(shm->wifi_join.password));
    strncpy(shm->wifi_join.ssid, ssid, sizeof(shm->wifi_join.ssid) - 1U);
    if (NULL != password) {
        strncpy(shm->wifi_join.password, password, sizeof(shm->wifi_join.password) - 1U);
    }
    shm_write_end(&shm->wifi_join.seq);
    return app_core_to_cm33(CMD_WIFI_JOIN, 0U, 0);
}

uint8_t app_core_rgb_mode(void)
{
    return s_rgb_mode;
}

void app_core_set_rgb_mode(uint8_t mode)
{
    if (mode < RGB_MODE_COUNT) {
        s_rgb_mode = mode;
        if (RGB_MODE_MANUAL == mode) {
            (void)rgb_clear();
        }
    }
}

void app_core_rgb_fill(uint8_t color)
{
    s_rgb_mode = RGB_MODE_MANUAL;
    s_rgb_color = color;
    (void)rgb_fill(color);
}

void app_core_set_page_reported(uint8_t page)
{
    s_page = page;
}

const shm_cm33_sensors_t *app_core_s33(void)  { return &s_s33; }
const shm_net_t          *app_core_net(void)  { return &s_net; }
const shm_wifi_scan_t    *app_core_scan(void) { return &s_scan; }
const shm_cm55_sensors_t *app_core_s55(void)  { return &s_s55; }
const shm_mqtt_t         *app_core_mqtt(void) { return &s_mqtt; }
bool app_core_cm33_alive(void)                { return s_hb33_stuck < 40U; }  /* 2 s */

/*----------------------------------------------------------------------------*/
static void exec_cmd(const app_cmd_t *c)
{
    switch ((app_cmd_id_t)c->id) {
    case CMD_RGB_CLEAR:
        s_rgb_mode = RGB_MODE_MANUAL;
        (void)rgb_clear();
        break;
    case CMD_RGB_FILL:
        app_core_rgb_fill((uint8_t)c->arg1);
        break;
    case CMD_RGB_PIXEL:
        s_rgb_mode = RGB_MODE_MANUAL;
        (void)rgb_pixel((uint8_t)(c->arg0 & 0xFFU), (uint8_t)(c->arg0 >> 8), (uint8_t)c->arg1);
        break;
    case CMD_RGB_MODE:
        app_core_set_rgb_mode((uint8_t)c->arg1);
        break;
    case CMD_UI_PAGE:
        if (NULL != s_hooks.on_page) {
            s_hooks.on_page((uint8_t)c->arg1);
        }
        break;
    case CMD_VIS_ENABLE:
        vision_request_enable(0 != c->arg1);
        break;
    case CMD_VIS_MODE:
        vision_request_mode((uint8_t)c->arg1);
        break;
    case CMD_VIS_CONF:
        vision_request_conf((uint8_t)c->arg1);
        break;
    case CMD_VIS_OPTS:
        vision_request_opts((uint8_t)c->arg1);
        break;
    case CMD_AI_CAPTURE:
    case CMD_AI_LOAD:
    case CMD_AI_UNLOAD:
    case CMD_AI_THRESH:
        ai_command(c);
        break;
    case CMD_UI_TOAST: {
        char t[sizeof(c->text) + 1U];
        memcpy(t, c->text, sizeof(c->text));
        t[sizeof(c->text)] = '\0';
        if (NULL != s_hooks.on_toast) {
            s_hooks.on_toast(t);
        }
        break;
    }
    default:
        break;
    }
}

/*----------------------------------------------------------------------------*/
/* RGB matrix animations: one colour byte per pixel, row-major, y=0 on top */
static uint8_t s_frame[RGB_W * RGB_H];

static void put(int x, int y, uint8_t c)
{
    if ((x >= 0) && (x < (int)RGB_W) && (y >= 0) && (y < (int)RGB_H)) {
        s_frame[(y * (int)RGB_W) + x] = c;
    }
}

static uint8_t level_color(int row_from_bottom)
{
    return (row_from_bottom >= 6) ? 1U : ((row_from_bottom >= 4) ? 3U : 2U);  /* red/yellow/green */
}

static void anim_level(void)
{
    /* four pots, 4 columns each */
    for (int p = 0; p < 4; p++) {
        int h = (int)(((uint32_t)s_s33.pot_raw[p] * RGB_H + 2047U) / 4095U);
        for (int r = 0; r < h; r++) {
            for (int x = p * 4; x < (p * 4) + 3; x++) {
                put(x, (int)RGB_H - 1 - r, level_color(r));
            }
        }
    }
}

static void anim_compass(void)
{
    /* arrow that keeps pointing north while the board turns */
    float a = -s_s33.heading_deg * (3.14159265f / 180.0f);
    float cx = 7.5f, cy = 3.5f;
    for (int i = 0; i <= 8; i++) {
        float t = (float)i / 8.0f;
        int x = (int)lroundf(cx + (t * 7.0f * sinf(a)));
        int y = (int)lroundf(cy - (t * 3.5f * cosf(a)));
        put(x, y, (i >= 6) ? 1U : 7U);
    }
    put(7, 3, 4U);
    put(8, 4, 4U);
}

static void anim_meter(float fraction, uint8_t color_hi)
{
    if (fraction < 0.0f) { fraction = 0.0f; }
    if (fraction > 1.0f) { fraction = 1.0f; }
    int cols = (int)lroundf(fraction * (float)RGB_W);
    for (int x = 0; x < cols; x++) {
        uint8_t c = (x >= 12) ? color_hi : ((x >= 8) ? 3U : 2U);
        for (int y = 1; y < (int)RGB_H - 1; y++) {
            put(x, y, c);
        }
    }
}

static void rgb_animate(void)
{
    if (!rgb_present() || (RGB_MODE_MANUAL == s_rgb_mode)) {
        return;
    }
    memset(s_frame, 0, sizeof(s_frame));
    switch (s_rgb_mode) {
    case RGB_MODE_LEVEL:
        anim_level();
        break;
    case RGB_MODE_COMPASS:
        anim_compass();
        break;
    case RGB_MODE_RADAR:
        anim_meter(s_s55.radar_motion / 40000.0f, s_s55.radar_presence ? 5U : 4U);
        if (s_s55.radar_presence) {
            put(15, 0, 2U);
        }
        break;
    case RGB_MODE_SOUND:
        anim_meter((s_s55.mic_dbfs + 70.0f) / 70.0f, 1U);
        break;
    default:
        break;
    }
    (void)rgb_frame(s_frame);
}

/*----------------------------------------------------------------------------*/
static void publish(void)
{
    app_shared_t *shm = app_shm();
    shm_cm55_sensors_t d;
    memset(&d, 0, sizeof(d));

    const capsense_state_t *cs = capsense_get();
    radar_state_t rs;
    radar_get(&rs);

    d.uptime_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    if (cs->answered && cs->live) {
        d.valid |= V55_CAPSENSE;
    }
    d.caps_btn0           = cs->btn0;
    d.caps_btn1           = cs->btn1;
    d.caps_slider         = cs->slider;
    d.caps_proto          = cs->proto;
    d.caps_switches       = cs->switches;
    d.caps_slider_touched = cs->slider_touched ? 1U : 0U;

    if (rs.ok) {
        d.valid |= V55_RADAR;
    }
    d.radar_energy   = rs.energy;
    d.radar_motion   = rs.motion;
    d.radar_presence = rs.presence ? 1U : 0U;
    d.radar_frames   = rs.frames;

    if (mic_ok()) {
        d.valid |= V55_MIC;
    }
    d.mic_dbfs      = mic_level_dbfs();
    d.mic_peak_dbfs = mic_peak_dbfs();

    if (display_ok()) {
        d.valid |= V55_DISPLAY | V55_TOUCH;
        uint16_t x, y;
        d.touch_pressed = display_touch(&x, &y) ? 1U : 0U;
        d.touch_x = x;
        d.touch_y = y;
    }
    if (rgb_present()) {
        d.valid |= V55_RGB_MATRIX;
    }
    if (vision_camera_ok()) {
        d.valid |= V55_CAMERA;
    }
    if (vision_npu_ok()) {
        d.valid |= V55_NPU;
    }
    d.ui_page   = s_page;
    d.rgb_mode  = s_rgb_mode;
    d.rgb_color = s_rgb_color;
    d.ui_fps    = s_s55.ui_fps;          /* maintained by ui.c */

    s_s55 = d;
    shm_publish(&shm->s55, &d, sizeof(d));
}

void app_core_init(const app_core_ui_hooks_t *hooks)
{
    if (NULL != hooks) {
        s_hooks = *hooks;
    }
    capsense_probe();
    (void)rgb_probe();
}

void app_core_tick(void)
{
    app_shared_t *shm = app_shm();
    app_cmd_t c;

    s_tick++;
    while (app_cmdq_pop(&shm->to_cm55, &c)) {
        exec_cmd(&c);
    }

    (void)shm_read(&shm->s33, &s_s33, sizeof(s_s33));
    (void)shm_read(&shm->net, &s_net, sizeof(s_net));
    (void)shm_read(&shm->wifi_scan, &s_scan, sizeof(s_scan));
    if (shm_read(&shm->mqtt, &s_mqtt, sizeof(s_mqtt))) {
        s_mqtt.host[sizeof(s_mqtt.host) - 1U] = '\0';
        s_mqtt.base[sizeof(s_mqtt.base) - 1U] = '\0';
        s_mqtt.last_error[sizeof(s_mqtt.last_error) - 1U] = '\0';
    }
    s_net.sta_ssid[32] = '\0';
    s_net.ap_ssid[32] = '\0';
    s_net.sta_ip[15] = '\0';
    s_net.ap_ip[15] = '\0';
    s_net.ap_pass[sizeof(s_net.ap_pass) - 1U] = '\0';
    s_net.last_error[sizeof(s_net.last_error) - 1U] = '\0';

    uint32_t hb = shm->cm33_heartbeat;
    s_hb33_stuck = (hb == s_last_hb33) ? (s_hb33_stuck + 1U) : 0U;
    s_last_hb33 = hb;

    vision_gfx_service();               /* camera power + registers (shared I2C) */
    capsense_poll();
    if (0U == (s_tick % RGB_ANIM_DIV)) {
        rgb_animate();
    }
    publish();
    shm->cm55_heartbeat++;
}

void app_core_set_fps(uint32_t fps)
{
    s_s55.ui_fps = fps;
}
