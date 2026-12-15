/*******************************************************************************
 * ui.c — LVGL touch dashboard (CM55, GFX task)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * All numbers come from app_core (shared-memory copies refreshed every 50 ms);
 * the widgets are refreshed by one LVGL timer every 100 ms. Floats are
 * formatted by hand because LVGL's built-in printf has no %f.
 ******************************************************************************/
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "src/misc/cache/instance/lv_image_cache.h"   /* lv_image_cache_drop() */

#include "app_core.h"
#include "fonts/cuee_fonts.h"
#include "ai_engine.h"
#include "app_shared.h"
#include "vision.h"

#define C_BG        lv_color_hex(0x0D1117)
#define C_CARD      lv_color_hex(0x161B22)
#define C_LINE      lv_color_hex(0x30363D)
#define C_MUTE      lv_color_hex(0x8B949E)
#define C_ACC       lv_color_hex(0xF0883E)
#define C_OK        lv_color_hex(0x3FB950)
#define C_BAD       lv_color_hex(0xF85149)
#define C_X         lv_color_hex(0xFF7B72)
#define C_Y         lv_color_hex(0x7EE787)
#define C_Z         lv_color_hex(0x79C0FF)

#define UI_REFRESH_MS   (100U)
#define CHART_POINTS    (100U)

static const char *const k_page_names[UI_PAGE_COUNT] = { "Home", "Motion", "Env", "Board", "Wi-Fi", "Vision" };
static const char *const k_rgb_modes[RGB_MODE_COUNT] = { "Manual", "Pots", "Compass", "Radar", "Sound" };
static const uint32_t    k_rgb_colors[8] = { 0x000000, 0xFF3030, 0x30FF30, 0xFFFF30,
                                             0x3060FF, 0xC040FF, 0x30FFFF, 0xFFFFFF };

/* widgets */
static lv_obj_t *s_tv, *s_status, *s_toast;
static lv_timer_t *s_toast_timer;
static lv_obj_t *h_t, *h_rh, *h_p, *h_head, *h_pres, *h_mic, *h_qr, *h_url;
static lv_obj_t *m_chart, *m_acc, *m_gyr, *m_tilt, *m_head, *m_needle, *m_cal;
static lv_chart_series_t *m_sx, *m_sy, *m_sz;
static lv_obj_t *e_t, *e_rh, *e_p, *e_alt, *e_chart;
static lv_chart_series_t *e_st;
static lv_obj_t *b_pot[4], *b_potl[4], *b_led_sw5, *b_led_sw6, *b_led_b0, *b_led_b1, *b_led_sw[4];
static lv_obj_t *b_slider, *b_caps, *b_led_sw_ui[2], *b_mode_btn[RGB_MODE_COUNT];
static lv_obj_t *w_state, *w_ip, *w_ap, *w_err, *w_list, *w_ap_sw, *w_dialog, *w_ta, *w_kb;
static lv_obj_t *w_ssid_lbl;
static lv_obj_t *h_mq, *h_mq_dot, *w_mq, *w_mq_sw;
static lv_obj_t *h_ai[AI_SOURCES];
static char      s_join_ssid[33];
static char      s_qr_text[96];
static uint32_t  s_last_scan_id = 0xFFFFFFFFU;
static lv_point_precise_t s_needle_pts[2];
static uint32_t  s_frames;
static float     s_temp_hist[CHART_POINTS];
static uint32_t  s_temp_n;

/* Vision page: 320x240 camera shown at 1.5x */
#define VIS_PREV_W      (480)
#define VIS_PREV_H      (360)
#define VIS_SCALE       (1.5f)
static const uint32_t k_box_colors[8] = { 0xF0883E, 0x3FB950, 0x79C0FF, 0xFF7B72,
                                          0xD2A8FF, 0xE3B341, 0x56D4DD, 0xFFFFFF };
static lv_obj_t *v_img, *v_msg, *v_crop, *v_big, *v_stat, *v_start, *v_start_l, *v_res;
static lv_obj_t *v_mode_btn[2], *v_conf, *v_conf_l, *v_opt_btn[2];
static lv_obj_t *v_box[SHM_VIS_MAX_DET], *v_boxl[SHM_VIS_MAX_DET];
static lv_image_dsc_t s_prev_dsc;
static uint16_t      *s_prev_px;
static shm_vision_t   s_vis;

/*----------------------------------------------------------------------------*/
static void fmt(char *b, size_t n, float v, int dec)
{
    if (v != v) {
        (void)snprintf(b, n, "--");
        return;
    }
    static const int32_t p10[] = { 1, 10, 100, 1000 };
    if (dec < 0) { dec = 0; }
    if (dec > 3) { dec = 3; }
    bool neg = (v < 0.0f);
    int32_t f = (int32_t)lroundf((neg ? -v : v) * (float)p10[dec]);
    if (0 == dec) {
        (void)snprintf(b, n, "%s%ld", (neg && f) ? "-" : "", (long)f);
    } else {
        (void)snprintf(b, n, "%s%ld.%0*ld", (neg && f) ? "-" : "", (long)(f / p10[dec]), dec,
                       (long)(f % p10[dec]));
    }
}

static lv_obj_t *card(lv_obj_t *parent, int32_t w, int32_t h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_bg_color(c, C_CARD, 0);
    lv_obj_set_style_border_color(c, C_LINE, 0);
    lv_obj_set_style_radius(c, 10, 0);
    lv_obj_set_style_pad_all(c, 8, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t *label(lv_obj_t *parent, const char *txt, const lv_font_t *font, lv_color_t col)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    return l;
}

/* big value tile: caption on top, value below */
static lv_obj_t *tile(lv_obj_t *parent, const char *caption, int32_t w, int32_t h)
{
    lv_obj_t *c = card(parent, w, h);
    lv_obj_t *cap = label(c, caption, &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(cap, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *v = label(c, "--", &lv_font_montserrat_40, lv_color_white());
    lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    return v;
}

static lv_obj_t *led(lv_obj_t *parent, const char *name)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_t *l = lv_led_create(row);
    lv_obj_set_size(l, 16, 16);
    lv_led_set_color(l, C_OK);
    lv_led_off(l);
    (void)label(row, name, &lv_font_montserrat_14, lv_color_white());
    return l;
}

static void led_set(lv_obj_t *l, bool on)
{
    if (on) {
        lv_led_on(l);
    } else {
        lv_led_off(l);
    }
}

/*============================================================================*
 * Event handlers
 *============================================================================*/
static void on_led_switch(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target_obj(e);
    uint32_t idx = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    (void)app_core_to_cm33(CMD_LED_SET, (uint16_t)idx, lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0);
}

static void on_rgb_mode(lv_event_t *e)
{
    app_core_set_rgb_mode((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

static void on_rgb_color(lv_event_t *e)
{
    app_core_rgb_fill((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

static void on_compass_reset(lv_event_t *e)
{
    (void)e;
    (void)app_core_to_cm33(CMD_MAG_CAL_RESET, 0U, 0);
    ui_toast("Compass: turn the board a full circle");
}

static void on_scan(lv_event_t *e)
{
    (void)e;
    (void)app_core_to_cm33(CMD_WIFI_SCAN, 0U, 0);
    lv_obj_clean(w_list);
    (void)lv_list_add_text(w_list, "Scanning...");
}

static void on_ap_switch(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target_obj(e);
    (void)app_core_to_cm33(CMD_WIFI_AP_TOGGLE, 0U, lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0);
}

static void on_mq_switch(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target_obj(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    if (on && ('\0' == app_core_mqtt()->host[0])) {
        ui_toast("Set the broker on the web page first");
    }
    (void)app_core_to_cm33(CMD_MQTT_ENABLE, 0U, on ? 1 : 0);
}

static void close_dialog(void)
{
    if (NULL != w_dialog) {
        lv_obj_delete(w_dialog);
        w_dialog = NULL;
        w_ta = NULL;
        w_kb = NULL;
    }
}

static void on_kb_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (LV_EVENT_READY == code) {
        const char *pw = lv_textarea_get_text(w_ta);
        if (app_core_wifi_join(s_join_ssid, pw)) {
            char msg[64];
            (void)snprintf(msg, sizeof(msg), "Joining %s ...", s_join_ssid);
            ui_toast(msg);
        }
        close_dialog();
    } else if (LV_EVENT_CANCEL == code) {
        close_dialog();
    }
}

static void open_join_dialog(const char *ssid)
{
    close_dialog();
    strncpy(s_join_ssid, ssid, sizeof(s_join_ssid) - 1U);
    s_join_ssid[sizeof(s_join_ssid) - 1U] = '\0';

    w_dialog = lv_obj_create(lv_layer_top());
    lv_obj_set_size(w_dialog, 800, 480);
    lv_obj_set_style_bg_color(w_dialog, C_BG, 0);
    lv_obj_set_style_bg_opa(w_dialog, LV_OPA_90, 0);
    lv_obj_set_style_border_width(w_dialog, 0, 0);
    lv_obj_remove_flag(w_dialog, LV_OBJ_FLAG_SCROLLABLE);

    char t[64];
    (void)snprintf(t, sizeof(t), "Password for \"%s\"", s_join_ssid);
    w_ssid_lbl = label(w_dialog, t, &cuee_thai_20, lv_color_white());
    lv_obj_align(w_ssid_lbl, LV_ALIGN_TOP_MID, 0, 10);

    w_ta = lv_textarea_create(w_dialog);
    lv_textarea_set_one_line(w_ta, true);
    lv_textarea_set_password_mode(w_ta, true);
    lv_textarea_set_max_length(w_ta, 63);
    lv_textarea_set_placeholder_text(w_ta, "(empty for an open network)");
    lv_obj_set_width(w_ta, 600);
    lv_obj_align(w_ta, LV_ALIGN_TOP_MID, 0, 50);

    w_kb = lv_keyboard_create(w_dialog);
    lv_obj_set_size(w_kb, 780, 300);
    lv_obj_align(w_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(w_kb, w_ta);
    lv_obj_add_event_cb(w_kb, on_kb_event, LV_EVENT_ALL, NULL);
}

static void on_ap_item(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target_obj(e);
    const char *ssid = (const char *)lv_event_get_user_data(e);
    (void)btn;
    if (NULL != ssid) {
        open_join_dialog(ssid);
    }
}

static void on_tab_changed(lv_event_t *e)
{
    (void)e;
    app_core_set_page_reported((uint8_t)lv_tabview_get_tab_active(s_tv));
}

static void on_frame(lv_event_t *e)
{
    (void)e;
    s_frames++;
}

static void on_vis_start(lv_event_t *e)
{
    (void)e;
    vision_request_enable(!vision_enabled());
}

static void on_vis_mode(lv_event_t *e)
{
    vision_request_mode((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

static void on_vis_conf(lv_event_t *e)
{
    vision_request_conf((uint8_t)lv_slider_get_value(lv_event_get_target_obj(e)));
}

static void on_vis_opt(lv_event_t *e)
{
    uint8_t bit = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    vision_request_opts((uint8_t)(vision_opts() ^ bit));
}

static void toast_hide(lv_timer_t *t)
{
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(t);
}

/*============================================================================*
 * Pages
 *============================================================================*/
static void build_home(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);

    /* left: six value tiles, 3 x 2 */
    lv_obj_t *grid = lv_obj_create(p);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, 486, 336);
    lv_obj_align(grid, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(grid, 8, 0);
    h_t    = tile(grid, "Temperature  C",  156, 160);
    h_rh   = tile(grid, "Humidity  %",     156, 160);
    h_p    = tile(grid, "Pressure  hPa",   156, 160);
    h_head = tile(grid, "Heading  deg",    156, 160);
    h_pres = tile(grid, "Radar",           156, 160);
    h_mic  = tile(grid, "Sound  dBFS",     156, 160);
    lv_obj_set_style_text_font(h_pres, &lv_font_montserrat_28, 0);

    /* below the tiles: on-board AI results (AI Studio on the web page) */
    lv_obj_t *ac = card(p, 486, 76);
    lv_obj_align(ac, LV_ALIGN_TOP_LEFT, 0, 344);
    static const char *const cap_ai[AI_SOURCES] = { "AI motion", "AI sound", "AI radar" };
    for (uint32_t i = 0U; i < AI_SOURCES; i++) {
        lv_obj_t *c = label(ac, cap_ai[i], &lv_font_montserrat_14, C_MUTE);
        lv_obj_align(c, LV_ALIGN_TOP_LEFT, (int32_t)(i * 156U), 0);
        h_ai[i] = label(ac, "no model", &cuee_thai_20, C_MUTE);
        lv_label_set_long_mode(h_ai[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(h_ai[i], 150);
        lv_obj_align(h_ai[i], LV_ALIGN_TOP_LEFT, (int32_t)(i * 156U), 20);
    }

    /* right: QR code of the web dashboard */
    lv_obj_t *qc = card(p, 190, 328);
    lv_obj_align(qc, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_t *cap = label(qc, "Open the dashboard", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(cap, LV_ALIGN_TOP_MID, 0, 0);
    h_qr = lv_qrcode_create(qc);
    lv_qrcode_set_size(h_qr, 160);
    lv_qrcode_set_dark_color(h_qr, lv_color_black());
    lv_qrcode_set_light_color(h_qr, lv_color_white());
    lv_obj_set_style_border_color(h_qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(h_qr, 6, 0);
    lv_obj_align(h_qr, LV_ALIGN_TOP_MID, 0, 26);
    h_url = label(qc, "waiting for Wi-Fi", &lv_font_montserrat_14, lv_color_white());
    lv_label_set_long_mode(h_url, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(h_url, 170);
    lv_obj_set_style_text_align(h_url, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(h_url, LV_ALIGN_BOTTOM_MID, 0, 0);

    /* right, below the QR: MQTT link */
    lv_obj_t *mc = card(p, 190, 84);
    lv_obj_align(mc, LV_ALIGN_TOP_RIGHT, 0, 336);
    lv_obj_t *mcap = label(mc, "MQTT", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(mcap, LV_ALIGN_TOP_LEFT, 0, 0);
    h_mq_dot = lv_obj_create(mc);
    lv_obj_remove_style_all(h_mq_dot);
    lv_obj_set_size(h_mq_dot, 12, 12);
    lv_obj_set_style_radius(h_mq_dot, 6, 0);
    lv_obj_set_style_bg_opa(h_mq_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(h_mq_dot, C_LINE, 0);
    lv_obj_align(h_mq_dot, LV_ALIGN_TOP_RIGHT, 0, 3);
    h_mq = label(mc, "off", &lv_font_montserrat_14, lv_color_white());
    lv_label_set_long_mode(h_mq, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(h_mq, 172, 40);
    lv_obj_align(h_mq, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

static void build_motion(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *c = card(p, 420, 420);
    lv_obj_align(c, LV_ALIGN_TOP_LEFT, 0, 0);
    (void)label(c, "Accelerometer  m/s2   (X red, Y green, Z blue)", &lv_font_montserrat_14, C_MUTE);
    m_chart = lv_chart_create(c);
    lv_obj_set_size(m_chart, 400, 230);
    lv_obj_align(m_chart, LV_ALIGN_TOP_LEFT, 0, 22);
    lv_chart_set_type(m_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(m_chart, CHART_POINTS);
    lv_chart_set_axis_range(m_chart, LV_CHART_AXIS_PRIMARY_Y, -200, 200);   /* x10 */
    lv_obj_set_style_size(m_chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(m_chart, C_BG, 0);
    m_sx = lv_chart_add_series(m_chart, C_X, LV_CHART_AXIS_PRIMARY_Y);
    m_sy = lv_chart_add_series(m_chart, C_Y, LV_CHART_AXIS_PRIMARY_Y);
    m_sz = lv_chart_add_series(m_chart, C_Z, LV_CHART_AXIS_PRIMARY_Y);
    m_acc = label(c, "acc --", &lv_font_montserrat_16, lv_color_white());
    lv_obj_align(m_acc, LV_ALIGN_BOTTOM_LEFT, 0, -70);
    m_gyr = label(c, "gyro --", &lv_font_montserrat_16, lv_color_white());
    lv_obj_align(m_gyr, LV_ALIGN_BOTTOM_LEFT, 0, -40);
    m_tilt = label(c, "pitch -- roll --", &lv_font_montserrat_16, C_ACC);
    lv_obj_align(m_tilt, LV_ALIGN_BOTTOM_LEFT, 0, -10);

    lv_obj_t *k = card(p, 250, 420);
    lv_obj_align(k, LV_ALIGN_TOP_RIGHT, 0, 0);
    (void)label(k, "Compass (BMM350)", &lv_font_montserrat_14, C_MUTE);
    lv_obj_t *dial = lv_arc_create(k);
    lv_obj_set_size(dial, 180, 180);
    lv_arc_set_bg_angles(dial, 0, 360);
    lv_arc_set_value(dial, 0);
    lv_obj_remove_style(dial, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(dial, C_LINE, 0);
    lv_obj_align(dial, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_t *n = label(k, "N", &lv_font_montserrat_16, C_BAD);
    lv_obj_align_to(n, dial, LV_ALIGN_TOP_MID, 0, 18);
    m_needle = lv_line_create(k);
    lv_obj_set_size(m_needle, 180, 180);
    lv_obj_align(m_needle, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_style_line_width(m_needle, 5, 0);
    lv_obj_set_style_line_color(m_needle, C_ACC, 0);
    lv_obj_set_style_line_rounded(m_needle, true, 0);
    s_needle_pts[0].x = 90; s_needle_pts[0].y = 90;
    s_needle_pts[1].x = 90; s_needle_pts[1].y = 25;
    lv_line_set_points(m_needle, s_needle_pts, 2);
    m_head = label(k, "--", &lv_font_montserrat_40, lv_color_white());
    lv_obj_align(m_head, LV_ALIGN_TOP_MID, 0, 214);
    m_cal = label(k, "", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(m_cal, LV_ALIGN_TOP_MID, 0, 266);
    lv_obj_t *b = lv_button_create(k);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, 0);
    (void)label(b, "Reset calibration", &lv_font_montserrat_16, lv_color_white());
    lv_obj_add_event_cb(b, on_compass_reset, LV_EVENT_CLICKED, NULL);
}

static void build_env(lv_obj_t *p)
{
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(p, 8, 0);
    lv_obj_set_style_pad_gap(p, 8, 0);
    e_t   = tile(p, "Temperature  C (SHT40)", 200, 120);
    e_rh  = tile(p, "Humidity  % (SHT40)",    200, 120);
    e_p   = tile(p, "Pressure  hPa (DPS368)", 200, 120);
    lv_obj_t *c = card(p, 616, 260);
    (void)label(c, "Temperature, last 10 s per point", &lv_font_montserrat_14, C_MUTE);
    e_alt = label(c, "altitude --", &lv_font_montserrat_16, C_ACC);
    lv_obj_align(e_alt, LV_ALIGN_TOP_RIGHT, 0, 0);
    e_chart = lv_chart_create(c);
    lv_obj_set_size(e_chart, 596, 210);
    lv_obj_align(e_chart, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_chart_set_type(e_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(e_chart, CHART_POINTS);
    lv_obj_set_style_size(e_chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(e_chart, C_BG, 0);
    e_st = lv_chart_add_series(e_chart, C_ACC, LV_CHART_AXIS_PRIMARY_Y);
}

static void build_board(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *c = card(p, 330, 420);
    lv_obj_align(c, LV_ALIGN_TOP_LEFT, 0, 0);
    (void)label(c, "Potentiometers  VR1..VR4", &lv_font_montserrat_14, C_MUTE);
    for (int i = 0; i < 4; i++) {
        b_pot[i] = lv_bar_create(c);
        lv_obj_set_size(b_pot[i], 210, 18);
        lv_bar_set_range(b_pot[i], 0, 4095);
        lv_obj_align(b_pot[i], LV_ALIGN_TOP_LEFT, 0, 28 + (i * 34));
        lv_obj_set_style_bg_color(b_pot[i], C_ACC, LV_PART_INDICATOR);
        b_potl[i] = label(c, "--", &lv_font_montserrat_14, lv_color_white());
        lv_obj_align(b_potl[i], LV_ALIGN_TOP_RIGHT, 0, 28 + (i * 34));
    }
    lv_obj_t *leds = lv_obj_create(c);
    lv_obj_remove_style_all(leds);
    lv_obj_set_size(leds, 310, 120);
    lv_obj_align(leds, LV_ALIGN_TOP_LEFT, 0, 170);
    lv_obj_set_flex_flow(leds, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(leds, 12, 0);
    b_led_sw5 = led(leds, "SW5");
    b_led_sw6 = led(leds, "SW6");
    b_led_b0  = led(leds, "BTN0");
    b_led_b1  = led(leds, "BTN1");
    static const char *const swn[4] = { "SW1", "SW2", "SW3", "SW4" };
    for (int i = 0; i < 4; i++) {
        b_led_sw[i] = led(leds, swn[i]);
    }
    lv_obj_t *sl = label(c, "CapSense slider", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(sl, LV_ALIGN_TOP_LEFT, 0, 300);
    b_slider = lv_bar_create(c);
    lv_obj_set_size(b_slider, 310, 18);
    lv_bar_set_range(b_slider, 0, 100);
    lv_obj_align(b_slider, LV_ALIGN_TOP_LEFT, 0, 324);
    b_caps = label(c, "", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(b_caps, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *r = card(p, 340, 420);
    lv_obj_align(r, LV_ALIGN_TOP_RIGHT, 0, 0);
    (void)label(r, "User LEDs", &lv_font_montserrat_14, C_MUTE);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *lbl = label(r, (0 == i) ? "LED 1" : "LED 2", &lv_font_montserrat_16, lv_color_white());
        lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, i * 160, 32);
        b_led_sw_ui[i] = lv_switch_create(r);
        lv_obj_align(b_led_sw_ui[i], LV_ALIGN_TOP_LEFT, (i * 160) + 64, 26);
        lv_obj_add_event_cb(b_led_sw_ui[i], on_led_switch, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)i);
    }
    lv_obj_t *rm = label(r, "RGB matrix mode", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(rm, LV_ALIGN_TOP_LEFT, 0, 80);
    for (uint32_t i = 0U; i < RGB_MODE_COUNT; i++) {
        b_mode_btn[i] = lv_button_create(r);
        lv_obj_set_size(b_mode_btn[i], 100, 44);
        lv_obj_align(b_mode_btn[i], LV_ALIGN_TOP_LEFT, (int32_t)((i % 3U) * 108U), (int32_t)(104U + ((i / 3U) * 52U)));
        lv_obj_t *t = label(b_mode_btn[i], k_rgb_modes[i], &lv_font_montserrat_14, lv_color_white());
        lv_obj_center(t);
        lv_obj_add_event_cb(b_mode_btn[i], on_rgb_mode, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    lv_obj_t *fl = label(r, "Fill colour (manual)", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(fl, LV_ALIGN_TOP_LEFT, 0, 220);
    for (uint32_t i = 0U; i < 8U; i++) {
        lv_obj_t *b = lv_button_create(r);
        lv_obj_set_size(b, 36, 36);
        lv_obj_set_style_bg_color(b, lv_color_hex(k_rgb_colors[i]), 0);
        lv_obj_set_style_border_color(b, C_LINE, 0);
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_align(b, LV_ALIGN_TOP_LEFT, (int32_t)(i * 40U), 246);
        lv_obj_add_event_cb(b, on_rgb_color, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

static void build_wifi(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *c = card(p, 300, 420);
    lv_obj_align(c, LV_ALIGN_TOP_LEFT, 0, 0);
    (void)label(c, "Status", &lv_font_montserrat_14, C_MUTE);
    w_state = label(c, "--", &lv_font_montserrat_20, lv_color_white());
    lv_obj_align(w_state, LV_ALIGN_TOP_LEFT, 0, 24);
    w_ip = label(c, "", &lv_font_montserrat_16, C_ACC);
    lv_label_set_long_mode(w_ip, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(w_ip, 280);
    lv_obj_align(w_ip, LV_ALIGN_TOP_LEFT, 0, 60);
    w_ap = label(c, "", &lv_font_montserrat_14, lv_color_white());
    lv_label_set_long_mode(w_ap, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(w_ap, 280);
    lv_obj_align(w_ap, LV_ALIGN_TOP_LEFT, 0, 150);
    w_err = label(c, "", &lv_font_montserrat_14, C_BAD);
    lv_label_set_long_mode(w_err, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(w_err, 280);
    lv_obj_align(w_err, LV_ALIGN_TOP_LEFT, 0, 222);
    w_mq = label(c, "", &lv_font_montserrat_14, C_MUTE);
    lv_label_set_long_mode(w_mq, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(w_mq, 280, 40);
    lv_obj_align(w_mq, LV_ALIGN_TOP_LEFT, 0, 262);
    lv_obj_t *mql = label(c, "MQTT", &lv_font_montserrat_16, lv_color_white());
    lv_obj_align(mql, LV_ALIGN_BOTTOM_LEFT, 0, -52);
    w_mq_sw = lv_switch_create(c);
    lv_obj_align(w_mq_sw, LV_ALIGN_BOTTOM_RIGHT, 0, -44);
    lv_obj_add_event_cb(w_mq_sw, on_mq_switch, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *apl = label(c, "Setup SoftAP", &lv_font_montserrat_16, lv_color_white());
    lv_obj_align(apl, LV_ALIGN_BOTTOM_LEFT, 0, -8);
    w_ap_sw = lv_switch_create(c);
    lv_obj_align(w_ap_sw, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(w_ap_sw, on_ap_switch, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *r = card(p, 370, 420);
    lv_obj_align(r, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_t *b = lv_button_create(r);
    lv_obj_set_width(b, 350);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_t *bl = label(b, LV_SYMBOL_WIFI "  Scan networks", &lv_font_montserrat_16, lv_color_white());
    lv_obj_center(bl);
    lv_obj_add_event_cb(b, on_scan, LV_EVENT_CLICKED, NULL);
    w_list = lv_list_create(r);
    lv_obj_set_style_text_font(w_list, &cuee_thai_16, 0);     /* Thai SSIDs */
    lv_obj_set_size(w_list, 350, 350);
    lv_obj_align(w_list, LV_ALIGN_BOTTOM_MID, 0, 0);
    (void)lv_list_add_text(w_list, "Tap Scan, then a network to join");
}

static lv_obj_t *small_button(lv_obj_t *parent, const char *txt, int32_t w, int32_t h)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_t *t = label(b, txt, &lv_font_montserrat_14, lv_color_white());
    lv_obj_center(t);
    return b;
}

static void build_vision(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);

    /* left: camera preview with overlays */
    lv_obj_t *pv = lv_obj_create(p);
    lv_obj_remove_style_all(pv);
    lv_obj_set_size(pv, VIS_PREV_W, VIS_PREV_H);
    lv_obj_align(pv, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(pv, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(pv, LV_OPA_COVER, 0);
    lv_obj_remove_flag(pv, LV_OBJ_FLAG_SCROLLABLE);
    v_img = lv_image_create(pv);
    lv_obj_set_pos(v_img, 0, 0);

    v_crop = lv_obj_create(pv);
    lv_obj_remove_style_all(v_crop);
    lv_obj_set_style_border_color(v_crop, C_ACC, 0);
    lv_obj_set_style_border_width(v_crop, 2, 0);
    lv_obj_add_flag(v_crop, LV_OBJ_FLAG_HIDDEN);

    for (uint32_t i = 0U; i < SHM_VIS_MAX_DET; i++) {
        lv_color_t col = lv_color_hex(k_box_colors[i % 8U]);
        v_box[i] = lv_obj_create(pv);
        lv_obj_remove_style_all(v_box[i]);
        lv_obj_set_style_border_color(v_box[i], col, 0);
        lv_obj_set_style_border_width(v_box[i], 2, 0);
        lv_obj_remove_flag(v_box[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(v_box[i], LV_OBJ_FLAG_HIDDEN);
        v_boxl[i] = label(pv, "", &lv_font_montserrat_14, lv_color_black());
        lv_obj_set_style_bg_color(v_boxl[i], col, 0);
        lv_obj_set_style_bg_opa(v_boxl[i], LV_OPA_COVER, 0);
        lv_obj_set_style_pad_hor(v_boxl[i], 3, 0);
        lv_obj_add_flag(v_boxl[i], LV_OBJ_FLAG_HIDDEN);
    }
    v_big = label(pv, "", &lv_font_montserrat_28, lv_color_white());
    lv_obj_set_style_bg_color(v_big, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(v_big, LV_OPA_60, 0);
    lv_obj_set_style_pad_all(v_big, 6, 0);
    lv_obj_align(v_big, LV_ALIGN_TOP_LEFT, 6, 6);
    lv_obj_add_flag(v_big, LV_OBJ_FLAG_HIDDEN);

    v_msg = label(pv, "Press Start", &lv_font_montserrat_20, lv_color_white());
    lv_label_set_long_mode(v_msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(v_msg, 420);
    lv_obj_set_style_text_align(v_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(v_msg, C_CARD, 0);
    lv_obj_set_style_bg_opa(v_msg, LV_OPA_80, 0);
    lv_obj_set_style_pad_all(v_msg, 10, 0);
    lv_obj_center(v_msg);

    v_stat = label(p, "", &lv_font_montserrat_14, C_MUTE);
    lv_label_set_long_mode(v_stat, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(v_stat, VIS_PREV_W);
    lv_obj_align(v_stat, LV_ALIGN_TOP_LEFT, 0, VIS_PREV_H + 8);

    /* right: controls + results */
    lv_obj_t *r = card(p, 196, 420);
    lv_obj_align(r, LV_ALIGN_TOP_RIGHT, 0, 0);
    v_start = lv_button_create(r);
    lv_obj_set_size(v_start, 178, 44);
    lv_obj_align(v_start, LV_ALIGN_TOP_MID, 0, 0);
    v_start_l = label(v_start, LV_SYMBOL_PLAY "  Start", &lv_font_montserrat_16, lv_color_white());
    lv_obj_center(v_start_l);
    lv_obj_add_event_cb(v_start, on_vis_start, LV_EVENT_CLICKED, NULL);

    static const char *const mode_txt[2] = { "Classify", "Detect" };
    for (uint32_t i = 0U; i < 2U; i++) {
        v_mode_btn[i] = small_button(r, mode_txt[i], 86, 38);
        lv_obj_align(v_mode_btn[i], LV_ALIGN_TOP_LEFT, (int32_t)(i * 92U), 54);
        lv_obj_add_event_cb(v_mode_btn[i], on_vis_mode, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    v_conf_l = label(r, "Threshold 35%", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(v_conf_l, LV_ALIGN_TOP_LEFT, 0, 102);
    v_conf = lv_slider_create(r);
    lv_obj_set_size(v_conf, 160, 12);
    lv_slider_set_range(v_conf, 5, 95);
    lv_slider_set_value(v_conf, vision_conf(), LV_ANIM_OFF);
    lv_obj_align(v_conf, LV_ALIGN_TOP_MID, 0, 128);
    lv_obj_add_event_cb(v_conf, on_vis_conf, LV_EVENT_VALUE_CHANGED, NULL);

    static const char *const opt_txt[2] = { "Mirror", "Flip" };
    static const uint8_t opt_bit[2] = { VIS_OPT_MIRROR, VIS_OPT_FLIP };
    for (uint32_t i = 0U; i < 2U; i++) {
        v_opt_btn[i] = small_button(r, opt_txt[i], 86, 34);
        lv_obj_align(v_opt_btn[i], LV_ALIGN_TOP_LEFT, (int32_t)(i * 92U), 152);
        lv_obj_add_event_cb(v_opt_btn[i], on_vis_opt, LV_EVENT_CLICKED, (void *)(uintptr_t)opt_bit[i]);
    }
    lv_obj_t *rl = label(r, "Results", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align(rl, LV_ALIGN_TOP_LEFT, 0, 196);
    v_res = label(r, "--", &lv_font_montserrat_14, lv_color_white());
    lv_label_set_long_mode(v_res, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_size(v_res, 178, 190);
    lv_obj_align(v_res, LV_ALIGN_TOP_LEFT, 0, 218);
}

/*============================================================================*
 * Periodic refresh
 *============================================================================*/
static const char *net_text(uint8_t st)
{
    switch (st) {
    case NET_STATE_INIT:       return "Starting Wi-Fi";
    case NET_STATE_CONNECTING: return "Connecting...";
    case NET_STATE_CONNECTED:  return LV_SYMBOL_WIFI " Connected";
    case NET_STATE_AP_ONLY:    return "Setup mode (SoftAP)";
    case NET_STATE_ERROR:      return "Wi-Fi error";
    default:                   return "Wi-Fi off";
    }
}

static const char *mqtt_text(uint8_t st)
{
    switch (st) {
    case MQTT_STATE_WAIT_NET:   return "waiting for Wi-Fi";
    case MQTT_STATE_CONNECTING: return "connecting...";
    case MQTT_STATE_CONNECTED:  return "connected";
    case MQTT_STATE_RETRY:      return "retrying";
    default:                    return "off";
    }
}

/* "connected  12 sent\nbroker.emqx.io:8883 TLS" */
static void mqtt_lines(char *buf, size_t n, const shm_mqtt_t *m)
{
    if (MQTT_STATE_OFF == m->state) {
        (void)snprintf(buf, n, "off\n%s", ('\0' != m->host[0]) ? m->host : "set up on the web page");
    } else if ((MQTT_STATE_RETRY == m->state) && ('\0' != m->last_error[0])) {
        (void)snprintf(buf, n, "retrying\n%s", m->last_error);
    } else if (MQTT_STATE_CONNECTED == m->state) {
        (void)snprintf(buf, n, "connected  %lu sent\n%s:%u%s", (unsigned long)m->tx_msgs, m->host,
                       (unsigned)m->port, m->tls ? " TLS" : "");
    } else {
        (void)snprintf(buf, n, "%s\n%s:%u", mqtt_text(m->state), m->host, (unsigned)m->port);
    }
}

static void refresh_wifi_list(const shm_wifi_scan_t *sc)
{
    static char ssids[SHM_WIFI_SCAN_MAX][33];
    if (sc->busy || (sc->scan_id == s_last_scan_id)) {
        return;
    }
    s_last_scan_id = sc->scan_id;
    if (0U == sc->scan_id) {
        return;                                            /* never scanned */
    }
    lv_obj_clean(w_list);
    if (0U == sc->count) {
        (void)lv_list_add_text(w_list, "No networks found");
    }
    for (uint32_t i = 0U; (i < sc->count) && (i < SHM_WIFI_SCAN_MAX); i++) {
        char t[64];
        memcpy(ssids[i], sc->ap[i].ssid, 32);
        ssids[i][32] = '\0';
        (void)snprintf(t, sizeof(t), "%.32s   %d dBm%s", ssids[i], (int)sc->ap[i].rssi,
                       sc->ap[i].secure ? "" : "   (open)");
        lv_obj_t *btn = lv_list_add_button(w_list, LV_SYMBOL_WIFI, t);
        lv_obj_add_event_cb(btn, on_ap_item, LV_EVENT_CLICKED, ssids[i]);
    }
}

static const char *vis_state_text(const shm_vision_t *v)
{
    switch (v->state) {
    case VIS_STATE_STARTING:  return "Starting camera...";
    case VIS_STATE_NO_CAMERA: return "Camera problem";
    case VIS_STATE_ERROR:     return "Vision error";
    case VIS_STATE_RUNNING:   return NULL;
    default:                  return "Press Start to open the camera";
    }
}

static void vis_hide_overlays(void)
{
    for (uint32_t i = 0U; i < SHM_VIS_MAX_DET; i++) {
        lv_obj_add_flag(v_box[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(v_boxl[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(v_crop, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(v_big, LV_OBJ_FLAG_HIDDEN);
}

static void vis_draw_result(const vision_result_t *res)
{
    char t[48];
    vis_hide_overlays();
    if ((NULL == res) || (NULL == res->model)) {
        return;
    }
    if (VIS_MODE_DETECT == res->mode) {
        for (uint32_t i = 0U; i < res->n_det; i++) {
            const vision_det_t *d = &res->det[i];
            int32_t x0 = (int32_t)lroundf(d->x0 * VIS_SCALE), y0 = (int32_t)lroundf(d->y0 * VIS_SCALE);
            int32_t x1 = (int32_t)lroundf(d->x1 * VIS_SCALE), y1 = (int32_t)lroundf(d->y1 * VIS_SCALE);
            lv_obj_set_pos(v_box[i], x0, y0);
            lv_obj_set_size(v_box[i], LV_MAX(x1 - x0, 4), LV_MAX(y1 - y0, 4));
            lv_obj_set_style_border_color(v_box[i], lv_color_hex(k_box_colors[d->cls % 8U]), 0);
            lv_obj_remove_flag(v_box[i], LV_OBJ_FLAG_HIDDEN);
            (void)snprintf(t, sizeof(t), "%s %d%%", res->model->labels[d->cls], (int)lroundf(d->score * 100.0f));
            lv_label_set_text(v_boxl[i], t);
            lv_obj_set_style_bg_color(v_boxl[i], lv_color_hex(k_box_colors[d->cls % 8U]), 0);
            lv_obj_update_layout(v_boxl[i]);
            int32_t lw = lv_obj_get_width(v_boxl[i]);
            int32_t lx = ((x0 + lw) > VIS_PREV_W) ? LV_MAX(VIS_PREV_W - lw, 0) : x0;
            lv_obj_set_pos(v_boxl[i], lx, (y0 >= 18) ? (y0 - 18) : y0);
            lv_obj_remove_flag(v_boxl[i], LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        lv_obj_set_pos(v_crop, (int32_t)lroundf((float)res->xf.crop_x * VIS_SCALE),
                       (int32_t)lroundf((float)res->xf.crop_y * VIS_SCALE));
        lv_obj_set_size(v_crop, (int32_t)lroundf((float)res->xf.crop_w * VIS_SCALE),
                        (int32_t)lroundf((float)res->xf.crop_h * VIS_SCALE));
        lv_obj_remove_flag(v_crop, LV_OBJ_FLAG_HIDDEN);
        if (res->n_top > 0U) {
            (void)snprintf(t, sizeof(t), "%s  %d%%", res->model->labels[res->top_cls[0]],
                           (int)lroundf(res->top_p[0] * 100.0f));
            lv_label_set_text(v_big, t);
            lv_obj_remove_flag(v_big, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void refresh_vision(void)
{
    char a[16], b[16], c[16], buf[200];
    const bool on = vision_enabled();
    (void)vision_status(&s_vis);
    s_vis.model[sizeof(s_vis.model) - 1U] = '\0';
    s_vis.detail[sizeof(s_vis.detail) - 1U] = '\0';

    /* controls */
    lv_label_set_text(v_start_l, on ? (LV_SYMBOL_STOP "  Stop") : (LV_SYMBOL_PLAY "  Start"));
    lv_obj_set_style_bg_color(v_start, on ? C_BAD : C_OK, 0);
    for (uint32_t i = 0U; i < 2U; i++) {
        bool avail = (0U == i) ? (0U != s_vis.has_cls) : (0U != s_vis.has_det);
        lv_obj_set_style_bg_color(v_mode_btn[i], (vision_mode() == i) ? C_ACC : C_LINE, 0);
        if (avail) {
            lv_obj_remove_state(v_mode_btn[i], LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(v_mode_btn[i], LV_STATE_DISABLED);
        }
    }
    (void)snprintf(a, sizeof(a), "Threshold %u%%", (unsigned)vision_conf());
    lv_label_set_text(v_conf_l, a);
    if (!lv_obj_has_state(v_conf, LV_STATE_PRESSED)) {
        lv_slider_set_value(v_conf, vision_conf(), LV_ANIM_OFF);
    }
    lv_obj_set_style_bg_color(v_opt_btn[0], (0U != (vision_opts() & VIS_OPT_MIRROR)) ? C_ACC : C_LINE, 0);
    lv_obj_set_style_bg_color(v_opt_btn[1], (0U != (vision_opts() & VIS_OPT_FLIP)) ? C_ACC : C_LINE, 0);

    /* preview */
    vision_view_t vv;
    if (on && vision_view(&vv) && vv.fresh) {
        if (NULL == s_prev_px) {
            s_prev_px = lv_malloc((size_t)VIS_PREV_W * VIS_PREV_H * 2U);
            if (NULL != s_prev_px) {
                memset(&s_prev_dsc, 0, sizeof(s_prev_dsc));
                s_prev_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
                s_prev_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
                s_prev_dsc.header.w = VIS_PREV_W;
                s_prev_dsc.header.h = VIS_PREV_H;
                s_prev_dsc.header.stride = VIS_PREV_W * 2;
                s_prev_dsc.data_size = (uint32_t)VIS_PREV_W * VIS_PREV_H * 2U;
                s_prev_dsc.data = (const uint8_t *)s_prev_px;
            }
        }
        if (NULL != s_prev_px) {
            vision_render(&vv, s_prev_px, VIS_PREV_W, VIS_PREV_H);
            lv_image_cache_drop(&s_prev_dsc);
            if (lv_image_get_src(v_img) != &s_prev_dsc) {
                lv_image_set_src(v_img, &s_prev_dsc);
            }
            lv_obj_invalidate(v_img);
        }
        vis_draw_result(vv.res);
    }
    if (!on || (VIS_STATE_RUNNING != s_vis.state)) {
        vis_hide_overlays();
    }

    /* message over the preview */
    const char *msg = vis_state_text(&s_vis);
    if (on && (VIS_STATE_RUNNING == s_vis.state) && (0U == s_vis.inferences)) {
        msg = "Waiting for the first frame...";
    }
    if (NULL != msg) {
        if ((VIS_STATE_NO_CAMERA == s_vis.state) || (VIS_STATE_ERROR == s_vis.state)) {
            (void)snprintf(buf, sizeof(buf), "%s\n%s", msg, s_vis.detail);
            lv_label_set_text(v_msg, buf);
        } else {
            lv_label_set_text(v_msg, msg);
        }
        lv_obj_remove_flag(v_msg, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(v_msg);
    } else {
        lv_obj_add_flag(v_msg, LV_OBJ_FLAG_HIDDEN);
    }

    /* statistics */
    if ('\0' != s_vis.model[0]) {
        fmt(a, sizeof(a), s_vis.infer_ms, 1);
        fmt(b, sizeof(b), s_vis.fps, 1);
        fmt(c, sizeof(c), s_vis.cam_fps, 0);
        (void)snprintf(buf, sizeof(buf), "%s  %s %ux%u   NPU %s ms   %s inf/s   cam %s fps",
                       (VIS_MODE_DETECT == s_vis.mode) ? "Detect" : "Classify", s_vis.model,
                       (unsigned)s_vis.in_w, (unsigned)s_vis.in_h, a, b, c);
    } else {
        (void)snprintf(buf, sizeof(buf), "Models: %s / %s", s_vis.has_cls ? s_vis.cls_model : "-",
                       s_vis.has_det ? s_vis.det_model : "-");
    }
    lv_label_set_text(v_stat, buf);

    /* result list */
    buf[0] = '\0';
    size_t len = 0U;
    if (VIS_STATE_RUNNING == s_vis.state) {
        if (VIS_MODE_DETECT == s_vis.mode) {
            if (0U == s_vis.n_det) {
                len += (size_t)snprintf(&buf[len], sizeof(buf) - len, "nothing above %u%%", (unsigned)s_vis.conf_pct);
            }
            for (uint32_t i = 0U; (i < s_vis.n_det) && (i < 9U) && (len < sizeof(buf)); i++) {
                s_vis.det[i].label[sizeof(s_vis.det[i].label) - 1U] = '\0';
                len += (size_t)snprintf(&buf[len], sizeof(buf) - len, "%u%%  %s\n",
                                        (unsigned)s_vis.det[i].score, s_vis.det[i].label);
            }
        } else {
            for (uint32_t i = 0U; (i < s_vis.n_top) && (len < sizeof(buf)); i++) {
                s_vis.top[i].label[sizeof(s_vis.top[i].label) - 1U] = '\0';
                len += (size_t)snprintf(&buf[len], sizeof(buf) - len, "%u%%  %.18s\n",
                                        (unsigned)s_vis.top[i].prob, s_vis.top[i].label);
            }
        }
    }
    lv_label_set_text(v_res, ('\0' != buf[0]) ? buf : "--");
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    static uint32_t n = 0U, last_ms = 0U, temp_div = 0U;
    char a[16], b[16], c[16], buf[160];
    const shm_cm33_sensors_t *s = app_core_s33();
    const shm_cm55_sensors_t *x = app_core_s55();
    const shm_net_t *net = app_core_net();
    const shm_mqtt_t *mq = app_core_mqtt();
    uint8_t page = (uint8_t)lv_tabview_get_tab_active(s_tv);
    n++;

    /* frame rate, once a second */
    uint32_t now = lv_tick_get();
    if ((now - last_ms) >= 1000U) {
        app_core_set_fps((s_frames * 1000U) / (now - last_ms));
        s_frames = 0U;
        last_ms = now;
    }

    /* status bar */
    const char *ip = ('\0' != net->sta_ip[0]) ? net->sta_ip : (net->ap_active ? net->ap_ip : "");
    (void)snprintf(buf, sizeof(buf), "%s  %s%s", net_text(net->state), ip,
                   app_core_cm33_alive() ? "" : "   CM33?");
    lv_label_set_text(s_status, buf);

    /* QR code: with a router link it carries the dashboard URL; in setup
     * mode it carries the SoftAP credentials (phone cameras join directly). */
    char qr[96];
    bool setup = net->ap_active && ('\0' == net->sta_ip[0]);
    if ('\0' != net->sta_ip[0]) {
        (void)snprintf(qr, sizeof(qr), "http://%s/", net->sta_ip);
    } else if (setup) {
        (void)snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", net->ap_ssid, net->ap_pass);
    } else {
        qr[0] = '\0';
    }
    if (0 != strcmp(qr, s_qr_text)) {
        strncpy(s_qr_text, qr, sizeof(s_qr_text) - 1U);
        if ('\0' != qr[0]) {
            (void)lv_qrcode_update(h_qr, qr, (uint32_t)strlen(qr));
            if (setup) {
                (void)snprintf(buf, sizeof(buf), "Scan to join \"%s\", then open http://%s/",
                               net->ap_ssid, net->ap_ip);
            } else {
                (void)snprintf(buf, sizeof(buf), "%s", qr);
            }
            lv_label_set_text(h_url, buf);
        } else {
            lv_label_set_text(h_url, "waiting for Wi-Fi");
        }
    }

    /* temperature history: one point every 10 s */
    if ((0U != (s->valid & V33_SHT40)) && (0U == (temp_div++ % 100U))) {
        if (s_temp_n < CHART_POINTS) {
            s_temp_hist[s_temp_n++] = s->temp_c;
        } else {
            memmove(s_temp_hist, &s_temp_hist[1], sizeof(float) * (CHART_POINTS - 1U));
            s_temp_hist[CHART_POINTS - 1U] = s->temp_c;
        }
        lv_chart_set_next_value(e_chart, e_st, (int32_t)lroundf(s->temp_c * 10.0f));
        float lo = 1e9f, hi = -1e9f;
        for (uint32_t i = 0U; i < s_temp_n; i++) {
            lo = fminf(lo, s_temp_hist[i]);
            hi = fmaxf(hi, s_temp_hist[i]);
        }
        lv_chart_set_axis_range(e_chart, LV_CHART_AXIS_PRIMARY_Y,
                                (int32_t)floorf(lo * 10.0f) - 10, (int32_t)ceilf(hi * 10.0f) + 10);
    }

    switch (page) {
    case 0:
        if (0U != (s->valid & V33_SHT40)) {
            fmt(a, sizeof(a), s->temp_c, 1); lv_label_set_text(h_t, a);
            fmt(a, sizeof(a), s->humidity_pct, 0); lv_label_set_text(h_rh, a);
        }
        if (0U != (s->valid & V33_DPS368)) {
            fmt(a, sizeof(a), s->pressure_hpa, 0); lv_label_set_text(h_p, a);
        }
        if (0U != (s->valid & V33_BMM350)) {
            fmt(a, sizeof(a), s->heading_deg, 0); lv_label_set_text(h_head, a);
        }
        if (0U != (x->valid & V55_RADAR)) {
            lv_label_set_text(h_pres, x->radar_presence ? "Presence" : "No one");
            lv_obj_set_style_text_color(h_pres, x->radar_presence ? C_OK : C_MUTE, 0);
        } else {
            lv_label_set_text(h_pres, "off");
        }
        if (0U != (x->valid & V55_MIC)) {
            fmt(a, sizeof(a), x->mic_dbfs, 0); lv_label_set_text(h_mic, a);
        }
        {
            shm_ai_t ai;
            if (ai_get(&ai)) {
                for (uint32_t i = 0U; i < AI_SOURCES; i++) {
                    const shm_ai_src_t *r = &ai.src[i];
                    char t[48];
                    if (0U == r->loaded) {
                        (void)snprintf(t, sizeof(t), "no model");
                    } else if (0U == r->data_ok) {
                        (void)snprintf(t, sizeof(t), "no data");
                    } else if (r->top < 0) {
                        (void)snprintf(t, sizeof(t), "? %u%%", (unsigned)r->score);
                    } else {
                        (void)snprintf(t, sizeof(t), "%.23s %u%%", r->labels[(uint8_t)r->top & 7U], (unsigned)r->score);
                    }
                    lv_label_set_text(h_ai[i], t);
                    lv_obj_set_style_text_color(h_ai[i], ((0U != r->loaded) && (r->top >= 0)) ? C_ACC : C_MUTE, 0);
                }
            }
        }
        mqtt_lines(buf, sizeof(buf), mq);
        lv_label_set_text(h_mq, buf);
        lv_obj_set_style_bg_color(h_mq_dot, (MQTT_STATE_CONNECTED == mq->state) ? C_OK :
                                  (MQTT_STATE_RETRY == mq->state) ? C_BAD : C_LINE, 0);
        break;

    case 1:
        if (0U != (s->valid & V33_BMI270)) {
            lv_chart_set_next_value(m_chart, m_sx, (int32_t)lroundf(s->acc[0] * 10.0f));
            lv_chart_set_next_value(m_chart, m_sy, (int32_t)lroundf(s->acc[1] * 10.0f));
            lv_chart_set_next_value(m_chart, m_sz, (int32_t)lroundf(s->acc[2] * 10.0f));
            fmt(a, sizeof(a), s->acc[0], 2); fmt(b, sizeof(b), s->acc[1], 2); fmt(c, sizeof(c), s->acc[2], 2);
            (void)snprintf(buf, sizeof(buf), "acc  X %s  Y %s  Z %s", a, b, c);
            lv_label_set_text(m_acc, buf);
            fmt(a, sizeof(a), s->gyr[0], 1); fmt(b, sizeof(b), s->gyr[1], 1); fmt(c, sizeof(c), s->gyr[2], 1);
            (void)snprintf(buf, sizeof(buf), "gyro X %s  Y %s  Z %s dps", a, b, c);
            lv_label_set_text(m_gyr, buf);
            fmt(a, sizeof(a), s->pitch_deg, 1); fmt(b, sizeof(b), s->roll_deg, 1);
            (void)snprintf(buf, sizeof(buf), "pitch %s   roll %s", a, b);
            lv_label_set_text(m_tilt, buf);
        }
        if (0U != (s->valid & V33_BMM350)) {
            float r = s->heading_deg * (3.14159265f / 180.0f);
            /* needle points to magnetic north as the board turns */
            s_needle_pts[1].x = 90 - (int32_t)lroundf(65.0f * sinf(r));
            s_needle_pts[1].y = 90 - (int32_t)lroundf(65.0f * cosf(r));
            lv_line_set_points(m_needle, s_needle_pts, 2);
            fmt(a, sizeof(a), s->heading_deg, 0);
            (void)snprintf(buf, sizeof(buf), "%s deg", a);
            lv_label_set_text(m_head, buf);
            lv_label_set_text(m_cal, s->mag_cal_valid ? "calibrated" : "turn the board a full circle");
        }
        break;

    case 2:
        if (0U != (s->valid & V33_SHT40)) {
            fmt(a, sizeof(a), s->temp_c, 2); lv_label_set_text(e_t, a);
            fmt(a, sizeof(a), s->humidity_pct, 1); lv_label_set_text(e_rh, a);
        }
        if (0U != (s->valid & V33_DPS368)) {
            fmt(a, sizeof(a), s->pressure_hpa, 1); lv_label_set_text(e_p, a);
            fmt(a, sizeof(a), s->altitude_m, 0);
            (void)snprintf(buf, sizeof(buf), "altitude %s m", a);
            lv_label_set_text(e_alt, buf);
        }
        break;

    case 3:
        for (int i = 0; i < 4; i++) {
            lv_bar_set_value(b_pot[i], s->pot_raw[i], LV_ANIM_OFF);
            (void)snprintf(a, sizeof(a), "%u mV", (unsigned)((s->pot_raw[i] * 1800U) / 4095U));
            lv_label_set_text(b_potl[i], a);
        }
        led_set(b_led_sw5, 0U != s->btn_sw5);
        led_set(b_led_sw6, 0U != s->btn_sw6);
        led_set(b_led_b0, 0U != x->caps_btn0);
        led_set(b_led_b1, 0U != x->caps_btn1);
        for (int i = 0; i < 4; i++) {
            led_set(b_led_sw[i], 0U != ((x->caps_switches >> i) & 1U));
        }
        lv_bar_set_value(b_slider, x->caps_slider, LV_ANIM_OFF);
        if (0U == (x->valid & V55_CAPSENSE)) {
            lv_label_set_text(b_caps, "CapSense not answering: SW12 ON, then restart");
        } else if (0U == x->caps_proto) {
            lv_label_set_text(b_caps, "CapSense legacy frame (no SW1-SW4)");
        } else {
            (void)snprintf(buf, sizeof(buf), "CapSense protocol 0x%02X", x->caps_proto);
            lv_label_set_text(b_caps, buf);
        }
        for (int i = 0; i < 2; i++) {
            if (!lv_obj_has_state(b_led_sw_ui[i], LV_STATE_PRESSED)) {
                if (0U != s->led[i]) {
                    lv_obj_add_state(b_led_sw_ui[i], LV_STATE_CHECKED);
                } else {
                    lv_obj_remove_state(b_led_sw_ui[i], LV_STATE_CHECKED);
                }
            }
        }
        for (uint32_t i = 0U; i < RGB_MODE_COUNT; i++) {
            lv_obj_set_style_bg_color(b_mode_btn[i], (app_core_rgb_mode() == i) ? C_ACC : C_LINE, 0);
        }
        break;

    case 4:
        lv_label_set_text(w_state, net_text(net->state));
        if ('\0' != net->sta_ip[0]) {
            (void)snprintf(buf, sizeof(buf), "%s\nhttp://%s/\n%d dBm  ch %u", net->sta_ssid, net->sta_ip,
                           (int)net->rssi, (unsigned)net->channel);
        } else if ('\0' != net->sta_ssid[0]) {
            (void)snprintf(buf, sizeof(buf), "%s", net->sta_ssid);
        } else {
            (void)snprintf(buf, sizeof(buf), "no network configured");
        }
        lv_label_set_text(w_ip, buf);
        if (net->ap_active) {
            (void)snprintf(buf, sizeof(buf), "SoftAP \"%s\"\npassword %s\nhttp://%s/  (%u clients)",
                           net->ap_ssid, net->ap_pass, net->ap_ip, (unsigned)net->ap_clients);
        } else {
            (void)snprintf(buf, sizeof(buf), "SoftAP off\nMAC %s", net->mac);
        }
        lv_label_set_text(w_ap, buf);
        lv_label_set_text(w_err, net->last_error);
        if (!lv_obj_has_state(w_ap_sw, LV_STATE_PRESSED)) {
            if (net->ap_active) {
                lv_obj_add_state(w_ap_sw, LV_STATE_CHECKED);
            } else {
                lv_obj_remove_state(w_ap_sw, LV_STATE_CHECKED);
            }
        }
        mqtt_lines(buf, sizeof(buf), mq);
        lv_label_set_text(w_mq, buf);
        lv_obj_set_style_text_color(w_mq, (MQTT_STATE_CONNECTED == mq->state) ? C_OK :
                                    (MQTT_STATE_RETRY == mq->state) ? C_BAD : C_MUTE, 0);
        if (!lv_obj_has_state(w_mq_sw, LV_STATE_PRESSED)) {
            if (mq->enabled) {
                lv_obj_add_state(w_mq_sw, LV_STATE_CHECKED);
            } else {
                lv_obj_remove_state(w_mq_sw, LV_STATE_CHECKED);
            }
        }
        refresh_wifi_list(app_core_scan());
        break;

    case UI_PAGE_VISION:
        refresh_vision();
        break;

    default:
        break;
    }
}

/*============================================================================*
 * Public
 *============================================================================*/
void ui_toast(const char *text)
{
    lv_label_set_text(s_toast, text);
    lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_toast);
    lv_timer_reset(s_toast_timer);
    lv_timer_resume(s_toast_timer);
}

void ui_show_page(uint8_t page)
{
    if (page < UI_PAGE_COUNT) {
        lv_tabview_set_active(s_tv, page, LV_ANIM_ON);
        app_core_set_page_reported(page);
    }
}

void ui_create(void)
{
    lv_display_t *disp = lv_display_get_default();
    lv_theme_t *th = lv_theme_default_init(disp, C_ACC, lv_color_hex(0x1F6FEB), true,
                                           &lv_font_montserrat_16);
    lv_display_set_theme(disp, th);
    lv_display_add_event_cb(disp, on_frame, LV_EVENT_RENDER_READY, NULL);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, C_BG, 0);

    /* top bar */
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 800, 40);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(bar, C_CARD, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = label(bar, "AIoT PSoC Edge E84", &lv_font_montserrat_20, C_ACC);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *by = label(bar, "by NKR ESID CUEE", &lv_font_montserrat_14, C_MUTE);
    lv_obj_align_to(by, title, LV_ALIGN_OUT_RIGHT_MID, 8, 2);
    s_status = label(bar, "", &lv_font_montserrat_14, lv_color_white());
    lv_obj_align(s_status, LV_ALIGN_RIGHT_MID, 0, 0);

    /* tabs on the left */
    s_tv = lv_tabview_create(scr);
    lv_obj_set_size(s_tv, 800, 440);
    lv_obj_align(s_tv, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_tabview_set_tab_bar_position(s_tv, LV_DIR_LEFT);
    lv_tabview_set_tab_bar_size(s_tv, 100);
    lv_obj_set_style_bg_color(s_tv, C_BG, 0);
    lv_obj_add_event_cb(s_tv, on_tab_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *pages[UI_PAGE_COUNT];
    for (uint32_t i = 0U; i < UI_PAGE_COUNT; i++) {
        pages[i] = lv_tabview_add_tab(s_tv, k_page_names[i]);
        lv_obj_set_style_pad_all(pages[i], 6, 0);
    }
    build_home(pages[0]);
    build_motion(pages[1]);
    build_env(pages[2]);
    build_board(pages[3]);
    build_wifi(pages[4]);
    build_vision(pages[5]);

    /* toast on the top layer */
    s_toast = lv_label_create(lv_layer_top());
    lv_obj_set_style_bg_color(s_toast, C_CARD, 0);
    lv_obj_set_style_bg_opa(s_toast, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_toast, C_ACC, 0);
    lv_obj_set_style_border_width(s_toast, 2, 0);
    lv_obj_set_style_radius(s_toast, 10, 0);
    lv_obj_set_style_pad_all(s_toast, 12, 0);
    lv_obj_set_style_text_font(s_toast, &cuee_thai_20, 0);   /* Thai + Latin */
    lv_obj_set_style_text_color(s_toast, lv_color_white(), 0);
    lv_obj_set_style_max_width(s_toast, 720, 0);                /* long text wraps */
    lv_obj_set_style_text_align(s_toast, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_toast, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    s_toast_timer = lv_timer_create(toast_hide, 3000, NULL);
    lv_timer_pause(s_toast_timer);

    (void)lv_timer_create(refresh, UI_REFRESH_MS, NULL);
}
