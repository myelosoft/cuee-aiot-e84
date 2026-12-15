/*******************************************************************************
 * api.c — JSON API shared by the web server and MQTT (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 *   GET  /api/state             every sensor + network status
 *   GET  /api/info              firmware / board info
 *   POST /api/led               i=0|1 & (on=0|1 | toggle=1)
 *   POST /api/rgb               mode=0..4 | fill=0..7 | clear=1 | x=&y=&c=
 *   POST /api/lcd               page=0..5 | toast=text
 *   POST /api/compass/reset
 *   POST /api/wifi/scan         start a scan                      (HTTP only)
 *   GET  /api/wifi/list         last scan result                  (HTTP only)
 *   POST /api/wifi/join         ssid=&pass=                       (HTTP only)
 *   POST /api/wifi/ap           on=0|1                            (HTTP only)
 *   GET  /api/vision            camera + NPU status, detections / top-5
 *   POST /api/vision            enable=0|1 & mode=classify|detect & conf=5..95 & opts=0..15
 *   GET  /api/mqtt              MQTT configuration + status       (HTTP only)
 *   POST /api/mqtt              enable= host= port= tls= user= pass= id= base=
 *                               interval= ha= cmd=                (HTTP only)
 *   POST /api/mqtt/ca           body = PEM; ?clear=1 removes it   (HTTP only)
 *   POST /api/wifi/forget       drop the saved network            (HTTP only)
 *   GET  /api/rules             rules + live state + variables    (HTTP only)
 *   POST /api/rules             body = one rule per line (text)   (HTTP only)
 *   GET|POST /api/time          server= tz=                       (HTTP only)
 *   GET  /api/storage           volume status + saved files       (HTTP only)
 *   POST /api/settings/reset    confirm=yes                       (HTTP only)
 *   POST /api/storage/format    confirm=yes                       (HTTP only)
 *   GET  /api/ai                on-board AI: models, labels, live results
 *   POST /api/ai/unload         src=motion|sound|radar            (HTTP only)
 *   POST /api/ai/threshold      src= & thr=0..100                 (HTTP only)
 *   (capture and model upload are binary: web_server.c)
 *
 * "HTTP only": refused (403) from MQTT and from the rules engine.
 ******************************************************************************/
#include "api.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "ai_link.h"
#include "modbus.h"
#include "app_shared.h"
#include "board_io.h"
#include "cmd_router.h"
#include "mqtt_client.h"
#include "net_manager.h"
#include "rules.h"
#include "settings.h"
#include "storage.h"
#include "time_sync.h"

static SemaphoreHandle_t s_lock;
static api_origin_t      s_from;          /* origin of the call in progress */

/*============================================================================*
 * parameters ("a=1&b=2", URL-encoded)
 *============================================================================*/
static int hexval(char c)
{
    if ((c >= '0') && (c <= '9')) { return c - '0'; }
    if ((c >= 'a') && (c <= 'f')) { return c - 'a' + 10; }
    if ((c >= 'A') && (c <= 'F')) { return c - 'A' + 10; }
    return -1;
}

typedef struct {
    const char *query;
    const char *body;
} params_t;

/* Find key (query first, then body), decoded into out. */
static bool get_param(const params_t *r, const char *key, char *out, size_t cap)
{
    const char *srcs[2] = { r->query, r->body };
    size_t klen = strlen(key);
    for (uint32_t s = 0U; s < 2U; s++) {
        const char *p = srcs[s];
        while ((NULL != p) && ('\0' != *p)) {
            if ((0 == strncmp(p, key, klen)) && ('=' == p[klen])) {
                /* Decode while copying, so `cap` limits the decoded text and
                 * an escape is never cut in half. */
                p += klen + 1U;
                size_t n = 0U;
                while (('\0' != *p) && ('&' != *p) && (n < (cap - 1U))) {
                    if (('%' == p[0]) && (hexval(p[1]) >= 0) && (hexval(p[2]) >= 0)) {
                        out[n++] = (char)((hexval(p[1]) << 4) | hexval(p[2]));
                        p += 3;
                    } else {
                        out[n++] = ('+' == *p) ? ' ' : *p;
                        p++;
                    }
                }
                out[n] = '\0';
                return true;
            }
            p = strchr(p, '&');
            if (NULL != p) {
                p++;
            }
        }
    }
    return false;
}

bool api_form_get(const char *form, const char *key, char *out, size_t cap)
{
    params_t r = { form, NULL };
    return (NULL != form) && (cap > 0U) && get_param(&r, key, out, cap);
}

size_t api_form_add(char *buf, size_t cap, size_t len, const char *key, const char *value)
{
    static const char hx[] = "0123456789ABCDEF";
    if ((len >= cap) || (NULL == value)) {
        return len;
    }
    int n = snprintf(&buf[len], cap - len, "%s%s=", (0U == len) ? "" : "&", key);
    if ((n < 0) || ((len + (size_t)n) >= cap)) {
        buf[len] = '\0';
        return len;
    }
    size_t o = len + (size_t)n;
    for (const char *v = value; '\0' != *v; v++) {
        unsigned char c = (unsigned char)*v;
        bool plain = ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
                     ((c >= '0') && (c <= '9')) || ('-' == c) || ('_' == c) || ('.' == c) || ('~' == c);
        if ((o + (plain ? 1U : 3U)) >= cap) {
            buf[len] = '\0';          /* does not fit: drop the whole pair */
            return len;
        }
        if (plain) {
            buf[o++] = (char)c;
        } else {
            buf[o++] = '%';
            buf[o++] = hx[c >> 4];
            buf[o++] = hx[c & 0x0FU];
        }
    }
    buf[o] = '\0';
    return o;
}

static bool get_int(const params_t *r, const char *key, long *v)
{
    char b[16];
    if (!get_param(r, key, b, sizeof(b)) || ('\0' == b[0])) {
        return false;
    }
    char *end = NULL;
    *v = strtol(b, &end, 10);
    return (NULL != end) && ('\0' == *end);
}

/*============================================================================*
 * JSON writer (no printf float dependency: newlib-nano has none by default)
 *============================================================================*/
typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
} jw_t;

static void jw_raw(jw_t *w, const char *s)
{
    size_t n = strlen(s);
    if ((w->len + n) < w->cap) {
        memcpy(&w->buf[w->len], s, n);
        w->len += n;
        w->buf[w->len] = '\0';
    }
}

static void jw_fmt(jw_t *w, const char *fmt, ...)
{
    if (w->len >= w->cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(&w->buf[w->len], w->cap - w->len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        w->len += (size_t)n;
        if (w->len >= w->cap) {
            w->len = w->cap - 1U;
        }
    }
}

static void jw_float(jw_t *w, float v, uint32_t decimals)
{
    static const int32_t pow10[] = { 1, 10, 100, 1000, 10000 };
    if (decimals > 4U) {
        decimals = 4U;
    }
    if ((v != v) || (v > 2.0e9f) || (v < -2.0e9f)) {    /* NaN / out of range */
        jw_raw(w, "null");
        return;
    }
    bool neg = (v < 0.0f);
    float a = neg ? -v : v;
    int32_t scale = pow10[decimals];
    int64_t fixed = (int64_t)((a * (float)scale) + 0.5f);
    int64_t ip = fixed / scale;
    int64_t fp = fixed % scale;
    if (0U == decimals) {
        jw_fmt(w, "%s%ld", (neg && (fixed != 0)) ? "-" : "", (long)ip);
    } else {
        jw_fmt(w, "%s%ld.%0*ld", (neg && (fixed != 0)) ? "-" : "", (long)ip,
               (int)decimals, (long)fp);
    }
}

static void jw_str(jw_t *w, const char *s)
{
    jw_raw(w, "\"");
    for (; '\0' != *s; s++) {
        char c = *s;
        if (('"' == c) || ('\\' == c)) {
            char e[3] = { '\\', c, '\0' };
            jw_raw(w, e);
        } else if ((unsigned char)c < 0x20U) {
            jw_fmt(w, "\\u%04x", (unsigned)(unsigned char)c);
        } else {
            char e[2] = { c, '\0' };
            jw_raw(w, e);
        }
    }
    jw_raw(w, "\"");
}

static void jw_key(jw_t *w, const char *k)
{
    if ((w->len > 0U) && ('{' != w->buf[w->len - 1U]) && ('[' != w->buf[w->len - 1U])) {
        jw_raw(w, ",");
    }
    jw_str(w, k);
    jw_raw(w, ":");
}

static void jw_kf(jw_t *w, const char *k, float v, uint32_t d)
{
    jw_key(w, k);
    jw_float(w, v, d);
}

/* value or null */
static void jw_kfv(jw_t *w, const char *k, float v, uint32_t d, bool valid)
{
    jw_key(w, k);
    if (valid) {
        jw_float(w, v, d);
    } else {
        jw_raw(w, "null");
    }
}

static void jw_ki(jw_t *w, const char *k, long v)
{
    jw_key(w, k);
    jw_fmt(w, "%ld", v);
}

static void jw_kiv(jw_t *w, const char *k, long v, bool valid)
{
    jw_key(w, k);
    if (valid) {
        jw_fmt(w, "%ld", v);
    } else {
        jw_raw(w, "null");
    }
}

static void jw_ks(jw_t *w, const char *k, const char *s)
{
    jw_key(w, k);
    jw_str(w, s);
}

static void jw_kb(jw_t *w, const char *k, bool b)
{
    jw_key(w, k);
    jw_raw(w, b ? "true" : "false");
}

static void jw_kfarr(jw_t *w, const char *k, const float *v, uint32_t n, uint32_t d, bool valid)
{
    jw_key(w, k);
    if (!valid) {
        jw_raw(w, "null");
        return;
    }
    jw_raw(w, "[");
    for (uint32_t i = 0U; i < n; i++) {
        if (i > 0U) {
            jw_raw(w, ",");
        }
        jw_float(w, v[i], d);
    }
    jw_raw(w, "]");
}

static int ok_json(jw_t *w)
{
    jw_raw(w, "{\"ok\":true}");
    return 200;
}

static int err_json(jw_t *w, int code, const char *msg)
{
    jw_raw(w, "{\"ok\":false,\"error\":");
    jw_str(w, msg);
    jw_raw(w, "}");
    return code;
}

/*============================================================================*
 * names
 *============================================================================*/
static const char *net_state_name(uint8_t s)
{
    switch (s) {
    case NET_STATE_INIT:       return "init";
    case NET_STATE_CONNECTING: return "connecting";
    case NET_STATE_CONNECTED:  return "connected";
    case NET_STATE_AP_ONLY:    return "setup-ap";
    case NET_STATE_ERROR:      return "error";
    default:                   return "off";
    }
}

static const char *mqtt_state_name(uint8_t s)
{
    switch (s) {
    case MQTT_STATE_WAIT_NET:   return "waiting-wifi";
    case MQTT_STATE_CONNECTING: return "connecting";
    case MQTT_STATE_CONNECTED:  return "connected";
    case MQTT_STATE_RETRY:      return "retrying";
    default:                    return "off";
    }
}

static const char *vis_state_name(uint8_t s)
{
    switch (s) {
    case VIS_STATE_STARTING:  return "starting";
    case VIS_STATE_RUNNING:   return "running";
    case VIS_STATE_NO_CAMERA: return "no_camera";
    case VIS_STATE_ERROR:     return "error";
    default:                  return "off";
    }
}

/* Reader copies (static: the lock serialises every caller). */
static shm_cm33_sensors_t s_a;
static shm_cm55_sensors_t s_b;
static shm_net_t          s_n;
static shm_mqtt_t         s_m;
static shm_vision_t       s_v;
static shm_vis_frame_t    s_f;
static shm_wifi_scan_t    s_sc;

static void read_net(void)
{
    (void)shm_read(&app_shm()->net, &s_n, sizeof(s_n));
    s_n.sta_ssid[32] = '\0';
    s_n.ap_ssid[32]  = '\0';
    s_n.sta_ip[sizeof(s_n.sta_ip) - 1U] = '\0';
    s_n.ap_ip[sizeof(s_n.ap_ip) - 1U] = '\0';
    s_n.mac[sizeof(s_n.mac) - 1U] = '\0';
    s_n.last_error[sizeof(s_n.last_error) - 1U] = '\0';
}

static void read_mqtt(void)
{
    (void)shm_read(&app_shm()->mqtt, &s_m, sizeof(s_m));
    s_m.host[sizeof(s_m.host) - 1U] = '\0';
    s_m.base[sizeof(s_m.base) - 1U] = '\0';
    s_m.client_id[sizeof(s_m.client_id) - 1U] = '\0';
    s_m.last_error[sizeof(s_m.last_error) - 1U] = '\0';
}

static void read_vision(void)
{
    (void)shm_read(&app_shm()->vision, &s_v, sizeof(s_v));
    (void)shm_read(&app_shm()->vision_frame, &s_f, sizeof(s_f));
    s_v.model[sizeof(s_v.model) - 1U] = '\0';
    s_v.cls_model[sizeof(s_v.cls_model) - 1U] = '\0';
    s_v.det_model[sizeof(s_v.det_model) - 1U] = '\0';
    s_v.detail[sizeof(s_v.detail) - 1U] = '\0';
    if (s_v.n_det > SHM_VIS_MAX_DET) {
        s_v.n_det = SHM_VIS_MAX_DET;
    }
    if (s_v.n_top > SHM_VIS_TOPK) {
        s_v.n_top = SHM_VIS_TOPK;
    }
    for (uint32_t i = 0U; i < SHM_VIS_MAX_DET; i++) {
        s_v.det[i].label[sizeof(s_v.det[i].label) - 1U] = '\0';
    }
    for (uint32_t i = 0U; i < SHM_VIS_TOPK; i++) {
        s_v.top[i].label[sizeof(s_v.top[i].label) - 1U] = '\0';
    }
}

/*============================================================================*
 * endpoints
 *============================================================================*/
static int api_state(jw_t *w)
{
    app_shared_t *shm = app_shm();
    (void)shm_read(&shm->s33, &s_a, sizeof(s_a));
    (void)shm_read(&shm->s55, &s_b, sizeof(s_b));
    read_net();
    read_mqtt();

    jw_raw(w, "{");
    jw_ki(w, "up", (long)(xTaskGetTickCount() / configTICK_RATE_HZ));
    {
        char iso[32];
        jw_ks(w, "time", (time_sync_valid() && time_sync_iso_local(iso, sizeof(iso))) ? iso : "");
    }

    jw_key(w, "cm33");
    jw_raw(w, "{");
    jw_ki(w, "valid", (long)s_a.valid);
    jw_ki(w, "n", (long)s_a.sample_count);
    jw_kfarr(w, "acc", s_a.acc, 3U, 3U, true);
    jw_kfarr(w, "gyr", s_a.gyr, 3U, 2U, true);
    jw_kf(w, "imu_t", s_a.imu_temp_c, 1U);
    jw_kf(w, "pitch", s_a.pitch_deg, 1U);
    jw_kf(w, "roll", s_a.roll_deg, 1U);
    jw_kfarr(w, "mag", s_a.mag, 3U, 1U, true);
    jw_kf(w, "head", s_a.heading_deg, 1U);
    jw_ki(w, "cal", (long)s_a.mag_cal_valid);
    jw_kf(w, "p", s_a.pressure_hpa, 2U);
    jw_kf(w, "bt", s_a.baro_temp_c, 2U);
    jw_kf(w, "alt", s_a.altitude_m, 1U);
    jw_kf(w, "t", s_a.temp_c, 2U);
    jw_kf(w, "rh", s_a.humidity_pct, 1U);
    jw_key(w, "pots");
    jw_fmt(w, "[%u,%u,%u,%u]", s_a.pot_raw[0], s_a.pot_raw[1], s_a.pot_raw[2], s_a.pot_raw[3]);
    jw_ki(w, "sw5", (long)s_a.btn_sw5);
    jw_ki(w, "sw6", (long)s_a.btn_sw6);
    jw_key(w, "led");
    jw_fmt(w, "[%u,%u]", s_a.led[0], s_a.led[1]);
    jw_ki(w, "heap", (long)s_a.heap_free);
    jw_ki(w, "heap_min", (long)s_a.heap_min_free);
    jw_raw(w, "}");

    jw_key(w, "cm55");
    jw_raw(w, "{");
    jw_ki(w, "ready", (long)shm->cm55_ready);
    jw_ki(w, "hb", (long)shm->cm55_heartbeat);
    jw_ki(w, "valid", (long)s_b.valid);
    jw_ki(w, "b0", (long)s_b.caps_btn0);
    jw_ki(w, "b1", (long)s_b.caps_btn1);
    jw_ki(w, "slider", (long)s_b.caps_slider);
    jw_ki(w, "slider_t", (long)s_b.caps_slider_touched);
    jw_ki(w, "proto", (long)s_b.caps_proto);
    jw_ki(w, "sw", (long)s_b.caps_switches);
    jw_kf(w, "r_energy", s_b.radar_energy, 0U);
    jw_kf(w, "r_motion", s_b.radar_motion, 0U);
    jw_ki(w, "r_pres", (long)s_b.radar_presence);
    jw_ki(w, "r_frames", (long)s_b.radar_frames);
    jw_kf(w, "mic", s_b.mic_dbfs, 1U);
    jw_kf(w, "mic_pk", s_b.mic_peak_dbfs, 1U);
    jw_ki(w, "touch", (long)s_b.touch_pressed);
    jw_ki(w, "tx", (long)s_b.touch_x);
    jw_ki(w, "ty", (long)s_b.touch_y);
    jw_ki(w, "page", (long)s_b.ui_page);
    jw_ki(w, "rgb_mode", (long)s_b.rgb_mode);
    jw_ki(w, "fps", (long)s_b.ui_fps);
    jw_raw(w, "}");

    jw_key(w, "net");
    jw_raw(w, "{");
    jw_ks(w, "state", net_state_name(s_n.state));
    jw_ks(w, "ssid", s_n.sta_ssid);
    jw_ks(w, "ip", s_n.sta_ip);
    jw_ki(w, "rssi", (long)s_n.rssi);
    jw_ki(w, "ch", (long)s_n.channel);
    jw_ki(w, "ap", (long)s_n.ap_active);
    jw_ks(w, "ap_ssid", s_n.ap_ssid);
    jw_ks(w, "ap_ip", s_n.ap_ip);
    jw_ki(w, "clients", (long)s_n.ap_clients);
    jw_ks(w, "mac", s_n.mac);
    jw_ks(w, "err", s_n.last_error);
    jw_ki(w, "req", (long)s_n.http_requests);
    jw_raw(w, "}");

    jw_key(w, "mqtt");
    jw_raw(w, "{");
    jw_ks(w, "state", mqtt_state_name(s_m.state));
    jw_ks(w, "host", s_m.host);
    jw_ks(w, "base", s_m.base);
    jw_ki(w, "tx", (long)s_m.tx_msgs);
    jw_ki(w, "rx", (long)s_m.rx_msgs);
    jw_raw(w, "}");

    jw_raw(w, "}");
    return 200;
}

static int api_info(jw_t *w)
{
    jw_raw(w, "{");
    jw_ks(w, "name", APP_FW_NAME);
    jw_ks(w, "version", APP_FW_VERSION);
    jw_ks(w, "built", __DATE__ " " __TIME__);
    jw_ks(w, "board", "TESAIoT Dev Kit (KIT_PSE84_AI SoM + QWA309)");
    jw_ks(w, "soc", "PSoC Edge E84 (PSE846GPS2DBZC4A)");
    jw_ks(w, "cores", "CM33_S boot | CM33_NS sensors+Wi-Fi+web+MQTT | CM55 LCD+radar+mic+camera+NPU");
    jw_raw(w, "}");
    return 200;
}

static int api_wifi_list(jw_t *w)
{
    (void)shm_read(&app_shm()->wifi_scan, &s_sc, sizeof(s_sc));
    jw_raw(w, "{");
    jw_ki(w, "busy", (long)s_sc.busy);
    jw_ki(w, "id", (long)s_sc.scan_id);
    jw_key(w, "aps");
    jw_raw(w, "[");
    for (uint32_t i = 0U; (i < s_sc.count) && (i < SHM_WIFI_SCAN_MAX); i++) {
        s_sc.ap[i].ssid[32] = '\0';
        jw_raw(w, (i > 0U) ? ",{" : "{");
        jw_ks(w, "ssid", s_sc.ap[i].ssid);
        jw_ki(w, "rssi", (long)s_sc.ap[i].rssi);
        jw_ki(w, "ch", (long)s_sc.ap[i].channel);
        jw_ki(w, "sec", (long)s_sc.ap[i].secure);
        jw_raw(w, "}");
    }
    jw_raw(w, "]}");
    return 200;
}

static int api_led(jw_t *w, const params_t *r)
{
    long i = 0, on = 0, t = 0;
    if (!get_int(r, "i", &i) || (i < 0) || (i >= (long)BOARD_LED_COUNT)) {
        return err_json(w, 400, "i must be 0 or 1");
    }
    if (get_int(r, "toggle", &t) && (0 != t)) {
        board_led_toggle((uint32_t)i);
    } else if (get_int(r, "on", &on)) {
        board_led_set((uint32_t)i, 0 != on);
    } else {
        return err_json(w, 400, "need on= or toggle=1");
    }
    return ok_json(w);
}

static int api_rgb(jw_t *w, const params_t *r)
{
    long v, x, y, c;
    bool ok;
    if (get_int(r, "mode", &v)) {
        ok = (v >= 0) && (v < (long)RGB_MODE_COUNT) && cmd_to_cm55(CMD_RGB_MODE, 0U, v, NULL);
    } else if (get_int(r, "fill", &v)) {
        ok = (v >= 0) && (v <= 7) && cmd_to_cm55(CMD_RGB_FILL, 0U, v, NULL);
    } else if (get_int(r, "clear", &v)) {
        ok = cmd_to_cm55(CMD_RGB_CLEAR, 0U, 0, NULL);
    } else if (get_int(r, "x", &x) && get_int(r, "y", &y) && get_int(r, "c", &c)) {
        ok = (x >= 0) && (x < 16) && (y >= 0) && (y < 8) && (c >= 0) && (c <= 7) &&
             cmd_to_cm55(CMD_RGB_PIXEL, (uint16_t)(x | (y << 8)), c, NULL);
    } else {
        return err_json(w, 400, "need mode= | fill= | clear=1 | x=&y=&c=");
    }
    return ok ? ok_json(w) : err_json(w, 503, "rejected or queue full");
}

static int api_lcd(jw_t *w, const params_t *r)
{
    long p;
    char text[sizeof(((app_cmd_t *)0)->text)];
    bool ok;
    if (get_int(r, "page", &p)) {
        ok = (p >= 0) && (p < 8) && cmd_to_cm55(CMD_UI_PAGE, 0U, p, NULL);
    } else if (get_param(r, "toast", text, sizeof(text))) {
        ok = cmd_to_cm55(CMD_UI_TOAST, 0U, 0, text);
    } else {
        return err_json(w, 400, "need page= or toast=");
    }
    return ok ? ok_json(w) : err_json(w, 503, "rejected or queue full");
}

static int api_vision(jw_t *w)
{
    read_vision();
    jw_raw(w, "{");
    jw_ks(w, "state", vis_state_name(s_v.state));
    jw_ks(w, "mode", (VIS_MODE_DETECT == s_v.mode) ? "detect" : "classify");
    jw_ki(w, "conf", (long)s_v.conf_pct);
    jw_ki(w, "opts", (long)s_v.opts);
    jw_ks(w, "model", s_v.model);
    jw_ks(w, "cls_model", s_v.has_cls ? s_v.cls_model : "");
    jw_ks(w, "det_model", s_v.has_det ? s_v.det_model : "");
    jw_key(w, "input");
    jw_fmt(w, "[%u,%u]", (unsigned)s_v.in_w, (unsigned)s_v.in_h);
    jw_ki(w, "frames", (long)s_v.frames);
    jw_ki(w, "inferences", (long)s_v.inferences);
    jw_ki(w, "result_id", (long)s_v.result_id);
    jw_kf(w, "cam_fps", s_v.cam_fps, 1U);
    jw_kf(w, "fps", s_v.fps, 1U);
    jw_kf(w, "npu_ms", s_v.infer_ms, 1U);
    jw_kf(w, "pre_ms", s_v.pre_ms, 1U);
    jw_kf(w, "post_ms", s_v.post_ms, 1U);
    jw_kf(w, "est_ms", s_v.est_ms, 1U);
    jw_ki(w, "arena", (long)s_v.arena_used);
    jw_ks(w, "detail", s_v.detail);
    jw_ki(w, "frame_no", (long)s_f.frame_no);
    jw_key(w, "cam");
    jw_fmt(w, "[%u,%u]", (unsigned)VIS_CAM_W, (unsigned)VIS_CAM_H);
    jw_key(w, "det");
    jw_raw(w, "[");
    for (uint32_t i = 0U; i < s_v.n_det; i++) {
        jw_raw(w, (0U == i) ? "{" : ",{");
        jw_ks(w, "label", s_v.det[i].label);
        jw_ki(w, "cls", (long)s_v.det[i].cls);
        jw_ki(w, "score", (long)s_v.det[i].score);
        jw_key(w, "box");
        jw_fmt(w, "[%u,%u,%u,%u]", (unsigned)s_v.det[i].x0, (unsigned)s_v.det[i].y0,
               (unsigned)s_v.det[i].x1, (unsigned)s_v.det[i].y1);
        jw_raw(w, "}");
    }
    jw_raw(w, "]");
    jw_key(w, "top");
    jw_raw(w, "[");
    for (uint32_t i = 0U; i < s_v.n_top; i++) {
        jw_raw(w, (0U == i) ? "{" : ",{");
        jw_ks(w, "label", s_v.top[i].label);
        jw_ki(w, "cls", (long)s_v.top[i].cls);
        jw_ki(w, "prob", (long)s_v.top[i].prob);
        jw_raw(w, "}");
    }
    jw_raw(w, "]");
    jw_raw(w, "}");
    return 200;
}

static int api_vision_set(jw_t *w, const params_t *r)
{
    long v;
    char m[12];
    bool any = false, ok = true;
    if (get_param(r, "mode", m, sizeof(m))) {
        long mode = (0 == strcmp(m, "detect") || 0 == strcmp(m, "1")) ? 1 :
                    (0 == strcmp(m, "classify") || 0 == strcmp(m, "0")) ? 0 : -1;
        if (mode < 0) {
            return err_json(w, 400, "mode=classify|detect");
        }
        ok &= cmd_to_cm55(CMD_VIS_MODE, 0U, mode, NULL);
        any = true;
    }
    if (get_int(r, "conf", &v)) {
        if ((v < 5) || (v > 95)) {
            return err_json(w, 400, "conf=5..95");
        }
        ok &= cmd_to_cm55(CMD_VIS_CONF, 0U, v, NULL);
        any = true;
    }
    if (get_int(r, "opts", &v)) {
        if ((v < 0) || (v > 15)) {
            return err_json(w, 400, "opts=0..15");
        }
        ok &= cmd_to_cm55(CMD_VIS_OPTS, 0U, v, NULL);
        any = true;
    }
    if (get_int(r, "enable", &v)) {
        if ((0 != v) && board_rs485_claimed()) {
            return err_json(w, 409, "Modbus/RS-485 uses the camera's P17.5/P17.7: turn Modbus off first");
        }
        ok &= cmd_to_cm55(CMD_VIS_ENABLE, 0U, (0 != v) ? 1 : 0, NULL);
        any = true;
    }
    if (!any) {
        return err_json(w, 400, "need enable=, mode=, conf= or opts=");
    }
    return ok ? ok_json(w) : err_json(w, 503, "rejected or queue full");
}

static int api_wifi_join(jw_t *w, const params_t *r)
{
    char ssid[33];
    char pass[65];
    if (!get_param(r, "ssid", ssid, sizeof(ssid)) || ('\0' == ssid[0])) {
        return err_json(w, 400, "ssid required");
    }
    if (!get_param(r, "pass", pass, sizeof(pass))) {
        pass[0] = '\0';
    }
    if ((('\0' != pass[0]) && (strlen(pass) < 8U)) || !net_request_join(ssid, pass)) {
        return err_json(w, 400, "invalid credentials (WPA2 needs 8..63 chars)");
    }
    return ok_json(w);
}

static int api_mqtt_get(jw_t *w)
{
    static mqtt_cfg_t c;
    mqtt_get_config(&c);
    read_mqtt();
    uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

    jw_raw(w, "{");
    jw_kb(w, "enable", c.enabled);
    jw_ks(w, "host", c.host);
    jw_ki(w, "port", (long)c.port);
    jw_ki(w, "tls", (long)c.tls);
    jw_ks(w, "user", c.user);
    jw_kb(w, "has_pass", '\0' != c.pass[0]);     /* the password is never sent back */
    jw_ks(w, "id", c.client_id);
    jw_ks(w, "base", c.base);
    jw_ki(w, "interval", (long)c.interval_s);
    jw_kb(w, "ha", c.ha);
    jw_kb(w, "cmd", c.remote_cmd);
    jw_kb(w, "custom_ca", mqtt_has_custom_ca());
    jw_ks(w, "state", mqtt_state_name(s_m.state));
    jw_ks(w, "err", s_m.last_error);
    jw_ks(w, "client_id", s_m.client_id);      /* effective values */
    jw_ks(w, "topic", s_m.base);
    jw_ki(w, "tx", (long)s_m.tx_msgs);
    jw_ki(w, "rx", (long)s_m.rx_msgs);
    jw_ki(w, "connects", (long)s_m.connects);
    jw_ki(w, "since_s", (MQTT_STATE_CONNECTED == s_m.state) ?
                        (long)((now_ms - s_m.connected_ms) / 1000U) : 0L);
    jw_raw(w, "}");
    return 200;
}

static bool get_bool(const params_t *r, const char *key, bool *b)
{
    long v;
    if (get_int(r, key, &v)) {
        *b = (0 != v);
        return true;
    }
    return false;
}

static int api_mqtt_set(jw_t *w, const params_t *r)
{
    static mqtt_cfg_t c;
    long v;
    mqtt_get_config(&c);
    (void)get_bool(r, "enable", &c.enabled);
    (void)get_bool(r, "ha", &c.ha);
    (void)get_bool(r, "cmd", &c.remote_cmd);
    (void)get_param(r, "host", c.host, sizeof(c.host));
    (void)get_param(r, "user", c.user, sizeof(c.user));
    (void)get_param(r, "pass", c.pass, sizeof(c.pass));
    (void)get_param(r, "id", c.client_id, sizeof(c.client_id));
    (void)get_param(r, "base", c.base, sizeof(c.base));
    if (get_int(r, "port", &v)) {
        if ((v < 1) || (v > 65535)) {
            return err_json(w, 400, "port 1..65535");
        }
        c.port = (uint16_t)v;
    }
    if (get_int(r, "tls", &v)) {
        if ((v < 0) || (v > 2)) {
            return err_json(w, 400, "tls 0 (off), 1 (verify) or 2 (no verify)");
        }
        c.tls = (uint8_t)v;
    }
    if (get_int(r, "interval", &v)) {
        if ((v < 1) || (v > 3600)) {
            return err_json(w, 400, "interval 1..3600 s");
        }
        c.interval_s = (uint16_t)v;
    }
    const char *why = mqtt_set_config(&c);
    if (NULL != why) {
        return err_json(w, 400, why);
    }
    if (API_FROM_HTTP == s_from) {
        /* saved as the same form the web page sends, password included */
        static char f[640];
        char num[8];
        size_t n = 0U;
        n = api_form_add(f, sizeof(f), n, "enable", c.enabled ? "1" : "0");
        n = api_form_add(f, sizeof(f), n, "host", c.host);
        (void)snprintf(num, sizeof(num), "%u", (unsigned)c.port);
        n = api_form_add(f, sizeof(f), n, "port", num);
        (void)snprintf(num, sizeof(num), "%u", (unsigned)c.tls);
        n = api_form_add(f, sizeof(f), n, "tls", num);
        n = api_form_add(f, sizeof(f), n, "user", c.user);
        n = api_form_add(f, sizeof(f), n, "pass", c.pass);
        n = api_form_add(f, sizeof(f), n, "id", c.client_id);
        n = api_form_add(f, sizeof(f), n, "base", c.base);
        (void)snprintf(num, sizeof(num), "%u", (unsigned)c.interval_s);
        n = api_form_add(f, sizeof(f), n, "interval", num);
        n = api_form_add(f, sizeof(f), n, "ha", c.ha ? "1" : "0");
        n = api_form_add(f, sizeof(f), n, "cmd", c.remote_cmd ? "1" : "0");
        (void)settings_put("mqtt", f, n);
    }
    return ok_json(w);
}

static int api_mqtt_ca(jw_t *w, const params_t *r)
{
    long clr = 0;
    const char *why;
    bool clear = get_int(r, "clear", &clr) && (0 != clr);
    if (clear) {
        why = mqtt_set_custom_ca(NULL, 0U);
    } else if (NULL != r->body) {
        why = mqtt_set_custom_ca(r->body, strlen(r->body));
    } else {
        why = "send the PEM as the request body";
    }
    if ((NULL == why) && (API_FROM_HTTP == s_from)) {
        if (clear) {
            (void)settings_erase("mqtt_ca");
        } else {
            (void)settings_put("mqtt_ca", r->body, strlen(r->body));
        }
    }
    return (NULL == why) ? ok_json(w) : err_json(w, 400, why);
}

static jw_t *s_list_w;

static void list_cb(const char *name, uint32_t size, void *ctx)
{
    (void)ctx;
    jw_t *w = s_list_w;
    jw_raw(w, ('[' == w->buf[w->len - 1U]) ? "{" : ",{");
    jw_ks(w, "name", name);
    jw_ki(w, "size", (long)size);
    jw_raw(w, "}");
}

static int api_storage(jw_t *w)
{
    storage_info_t si;
    bool ok = storage_info(&si);
    jw_raw(w, "{");
    jw_kb(w, "ready", storage_ready());
    jw_ks(w, "status", storage_status());
    jw_ki(w, "total_kb", (long)si.total_kb);
    jw_kiv(w, "used_kb", (long)si.used_kb, ok);
    jw_ki(w, "writes", (long)si.writes);
    jw_ki(w, "errors", (long)si.errors);
    jw_ki(w, "pending", (long)settings_pending());
    jw_ki(w, "guard_parks", (long)si.guard_parks);
    jw_key(w, "files");
    jw_raw(w, "[");
    s_list_w = w;
    (void)storage_list("/cuee", list_cb, NULL);
    jw_raw(w, "]}");
    return 200;
}

static bool confirmed(const params_t *r)
{
    char c[8];
    return get_param(r, "confirm", c, sizeof(c)) && (0 == strcmp(c, "yes"));
}

static int api_time(jw_t *w, const params_t *r, bool is_post)
{
    if (is_post) {
        char srv[64];
        long tz;
        bool any = false;
        if (get_param(r, "server", srv, sizeof(srv))) {
            any = true;
        } else {
            srv[0] = '\0';
        }
        if (!get_int(r, "tz", &tz)) {
            tz = (long)time_sync_tz_min();
        } else {
            any = true;
        }
        if (!any) {
            return err_json(w, 400, "need server= and/or tz= (minutes east of UTC)");
        }
        const char *why = time_sync_config(('\0' != srv[0]) ? srv : NULL, (int32_t)tz);
        if (NULL != why) {
            return err_json(w, 400, why);
        }
        if (API_FROM_HTTP == s_from) {
            char f[128];
            char num[12];
            size_t n = api_form_add(f, sizeof(f), 0U, "server", time_sync_server());
            (void)snprintf(num, sizeof(num), "%ld", (long)time_sync_tz_min());
            n = api_form_add(f, sizeof(f), n, "tz", num);
            (void)settings_put("time", f, n);
        }
        return ok_json(w);
    }
    char iso[32];
    jw_raw(w, "{");
    jw_kb(w, "synced", time_sync_valid());
    jw_ki(w, "epoch", (long)time_sync_epoch());
    jw_ks(w, "local", time_sync_iso_local(iso, sizeof(iso)) ? iso : "");
    jw_ki(w, "tz", (long)time_sync_tz_min());
    jw_ks(w, "server", time_sync_server());
    jw_ki(w, "last_sync_s", (long)time_sync_age_s());
    jw_raw(w, "}");
    return 200;
}

static int api_ai(jw_t *w, const char *path, const params_t *r, bool is_post)
{
    char v[16];
    int src = get_param(r, "src", v, sizeof(v)) ? ai_link_src(v) : -1;
    if (0 == strcmp(path, "/api/ai/unload")) {
        if (!is_post || (src < 0)) {
            return err_json(w, 400, "POST src=motion|sound|radar");
        }
        return ai_link_unload((uint32_t)src) ? ok_json(w) : err_json(w, 503, "CM55 busy");
    }
    if (0 == strcmp(path, "/api/ai/threshold")) {
        long t;
        if (!is_post || (src < 0) || !get_int(r, "thr", &t) || (t < 0) || (t > 100)) {
            return err_json(w, 400, "POST src= & thr=0..100");
        }
        return ai_link_threshold((uint32_t)src, (uint32_t)t) ? ok_json(w) : err_json(w, 503, "CM55 busy");
    }
    if (0 != strcmp(path, "/api/ai")) {
        return err_json(w, 404, "no such endpoint");
    }
    shm_ai_t a;
    bool ok = (0U != app_shm()->cm55_ready) && ai_link_state(&a);
    jw_raw(w, "{");
    jw_kb(w, "alive", ok && (0U != a.alive));
    for (uint32_t i = 0U; i < AI_SOURCES; i++) {
        const shm_ai_src_t *s = &a.src[i];
        jw_key(w, ai_link_src_name(i));
        jw_raw(w, "{");
        bool on = ok && (0U != s->loaded);
        jw_kb(w, "loaded", on);
        jw_kb(w, "data", ok && (0U != s->data_ok));
        if (on) {
            char name[30];
            (void)snprintf(name, sizeof(name), "%s", s->name);
            jw_ks(w, "model", name);
            jw_ki(w, "threshold", (long)s->threshold);
            jw_key(w, "labels");
            jw_raw(w, "[");
            uint32_t n = (s->n_labels <= AI_SHM_LABELS) ? s->n_labels : AI_SHM_LABELS;
            for (uint32_t k = 0U; k < n; k++) {
                char lab[24];
                (void)snprintf(lab, sizeof(lab), "%s", s->labels[k]);
                jw_raw(w, (0U == k) ? "" : ",");
                jw_str(w, lab);
            }
            jw_raw(w, "]");
            jw_key(w, "prob");
            jw_raw(w, "[");
            for (uint32_t k = 0U; k < n; k++) {
                jw_fmt(w, "%s%u", (0U == k) ? "" : ",", (unsigned)s->prob[k]);
            }
            jw_raw(w, "]");
            jw_ki(w, "top", (long)s->top);
            jw_ki(w, "score", (long)s->score);
            jw_ki(w, "runs", (long)s->runs);
            jw_ki(w, "infer_us", (long)s->infer_us);
        }
        jw_raw(w, "}");
    }
    jw_raw(w, "}");
    return 200;
}

/* Modbus RTU on the RS-485 port (services/modbus.c). Reading is open to MQTT;
 * port, points and scans only from the web page; writes from the web page and
 * rules, and from MQTT only when "mqttw" is on. */
static int api_modbus(api_origin_t from, jw_t *w, const char *path, const params_t *r, bool is_post)
{
    const char *form = ((NULL != r->body) && ('\0' != r->body[0])) ? r->body : ((NULL != r->query) ? r->query : "");
    bool local = (API_FROM_HTTP == from) || (API_FROM_BOOT == from);
    if (0 == strcmp(path, "/api/modbus/write")) {
        if (!is_post) {
            return err_json(w, 405, "POST slave= addr= value= (or fc=16 values=1,2)");
        }
        if ((API_FROM_MQTT == from) && !modbus_mqtt_writes_allowed()) {
            return err_json(w, 403, "Modbus writes from MQTT are off (web page: allow MQTT writes)");
        }
        int code = 200;
        w->len += modbus_request_json(form, true, &w->buf[w->len], w->cap - w->len, &code);
        return code;
    }
    if (0 == strcmp(path, "/api/modbus")) {
        if (!is_post) {
            w->len += modbus_json(&w->buf[w->len], w->cap - w->len);
            return 200;
        }
        if (!local) {
            return err_json(w, 403, "settings only from the web page");
        }
        const char *why = modbus_set_port(form, true);
        return (NULL == why) ? ok_json(w) : err_json(w, 400, why);
    }
    if (!local) {
        return err_json(w, 403, "only from the web page");
    }
    if (0 == strcmp(path, "/api/modbus/points")) {
        if (!is_post) {
            w->len += modbus_points_text(&w->buf[w->len], w->cap - w->len);
            return 200;
        }
        const char *why = modbus_set_points((NULL != r->body) ? r->body : "", true);
        return (NULL == why) ? ok_json(w) : err_json(w, 400, why);
    }
    if (0 == strcmp(path, "/api/modbus/request")) {
        int code = 200;
        w->len += modbus_request_json(form, false, &w->buf[w->len], w->cap - w->len, &code);
        return code;
    }
    if (0 == strcmp(path, "/api/modbus/scan")) {
        long from_s = 1, to_s = 10, fc = 3, addr = 0;
        char v[16];
        (void)get_int(r, "from", &from_s);
        (void)get_int(r, "to", &to_s);
        (void)get_int(r, "fc", &fc);
        if (get_param(r, "addr", v, sizeof(v))) {
            char *end = NULL;
            addr = strtol(v, &end, 0);                   /* 257 or 0x0101 */
            if ((end == v) || ('\0' != *end)) {
                addr = -1;
            }
        }
        if (!is_post || (addr < 0) || (addr > 65535) || (from_s < 1) || (to_s > 247) || (fc < 1) || (fc > 4)) {
            return err_json(w, 400, "POST from=1 to=247 fc=1..4 addr=0..65535");
        }
        const char *why = modbus_scan((uint8_t)from_s, (uint8_t)to_s, (uint8_t)fc, (uint16_t)addr);
        return (NULL == why) ? ok_json(w) : err_json(w, 400, why);
    }
    return err_json(w, 404, "no such endpoint");
}

static int api_rules(jw_t *w, const params_t *r, bool is_post)
{
    if (is_post) {
        const char *why = rules_set((NULL != r->body) ? r->body : "", API_FROM_HTTP == s_from);
        return (NULL == why) ? ok_json(w) : err_json(w, 400, why);
    }
    w->len += rules_json(&w->buf[w->len], w->cap - w->len);
    return 200;
}

/*============================================================================*
 * dispatch
 *============================================================================*/
void api_init(void)
{
    if (NULL == s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
}

static int dispatch(api_origin_t from, bool is_post, const char *p, const params_t *r, jw_t *w)
{
    bool local_only = (0 == strncmp(p, "/api/wifi", 9)) || (0 == strncmp(p, "/api/mqtt", 9)) ||
                      (0 == strncmp(p, "/api/storage", 12)) || (0 == strncmp(p, "/api/settings", 13)) ||
                      (0 == strncmp(p, "/api/rules", 10)) || (0 == strncmp(p, "/api/time", 9)) ||
                      (0 == strncmp(p, "/api/ai/", 8));
    if (((API_FROM_MQTT == from) || (API_FROM_RULE == from)) && local_only) {
        return err_json(w, 403, "settings only from the web page");
    }

    if (0 == strcmp(p, "/api/state")) {
        return api_state(w);
    } else if (0 == strcmp(p, "/api/info")) {
        return api_info(w);
    } else if (0 == strcmp(p, "/api/led")) {
        return api_led(w, r);
    } else if (0 == strcmp(p, "/api/rgb")) {
        return api_rgb(w, r);
    } else if (0 == strcmp(p, "/api/lcd")) {
        return api_lcd(w, r);
    } else if (0 == strcmp(p, "/api/compass/reset")) {
        app_cmd_t c = { .id = CMD_MAG_CAL_RESET };
        cmd_execute(&c);
        return ok_json(w);
    } else if (0 == strcmp(p, "/api/wifi/scan")) {
        return net_request_scan() ? ok_json(w) : err_json(w, 503, "busy");
    } else if (0 == strcmp(p, "/api/wifi/list")) {
        return api_wifi_list(w);
    } else if (0 == strcmp(p, "/api/wifi/join")) {
        return api_wifi_join(w, r);
    } else if (0 == strcmp(p, "/api/wifi/ap")) {
        long on = 0;
        if (get_int(r, "on", &on) && net_request_ap(0 != on)) {
            return ok_json(w);
        }
        return err_json(w, 400, "need on=0|1");
    } else if (0 == strcmp(p, "/api/vision")) {
        return is_post ? api_vision_set(w, r) : api_vision(w);
    } else if (0 == strcmp(p, "/api/mqtt")) {
        return is_post ? api_mqtt_set(w, r) : api_mqtt_get(w);
    } else if (0 == strcmp(p, "/api/mqtt/ca")) {
        return is_post ? api_mqtt_ca(w, r) : err_json(w, 405, "POST the PEM");
    } else if (0 == strcmp(p, "/api/wifi/forget")) {
        return settings_erase("wifi") ? ok_json(w) : err_json(w, 503, "storage busy");
    } else if (0 == strcmp(p, "/api/storage")) {
        return api_storage(w);
    } else if (0 == strcmp(p, "/api/storage/format")) {
        if (!is_post || !confirmed(r)) {
            return err_json(w, 400, "POST confirm=yes (erases every saved setting and file)");
        }
        return storage_format() ? ok_json(w) : err_json(w, 500, "format failed");
    } else if (0 == strcmp(p, "/api/settings/reset")) {
        if (!is_post || !confirmed(r)) {
            return err_json(w, 400, "POST confirm=yes (forgets Wi-Fi, MQTT, time, rules)");
        }
        return settings_erase_all() ? ok_json(w) : err_json(w, 503, "storage unavailable");
    } else if (0 == strcmp(p, "/api/time")) {
        return api_time(w, r, is_post);
    } else if ((0 == strcmp(p, "/api/modbus")) || (0 == strncmp(p, "/api/modbus/", 12))) {
        return api_modbus(from, w, p, r, is_post);
    } else if ((0 == strcmp(p, "/api/ai")) || (0 == strncmp(p, "/api/ai/", 8))) {
        return api_ai(w, p, r, is_post);
    } else if (0 == strcmp(p, "/api/rules")) {
        return api_rules(w, r, is_post);
    }
    return err_json(w, 404, "no such endpoint");
}

int api_call(api_origin_t from, bool is_post, const char *path, const char *query,
             const char *body, char *out, size_t cap, size_t *out_len)
{
    jw_t w = { out, cap, 0U };
    params_t r = { query, body };
    out[0] = '\0';
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    s_from = from;
    int code = dispatch(from, is_post, path, &r, &w);
    (void)xSemaphoreGive(s_lock);
    if (NULL != out_len) {
        *out_len = w.len;
    }
    return code;
}

/*============================================================================*
 * MQTT telemetry: flat keys, null for sensors that are not answering
 *============================================================================*/
size_t api_telemetry(char *out, size_t cap)
{
    jw_t w = { out, cap, 0U };
    app_shared_t *shm = app_shm();
    out[0] = '\0';

    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    (void)shm_read(&shm->s33, &s_a, sizeof(s_a));
    (void)shm_read(&shm->s55, &s_b, sizeof(s_b));
    read_net();
    read_vision();
    bool m55 = (0U != shm->cm55_ready);
    uint32_t a = s_a.valid;
    uint32_t b = m55 ? s_b.valid : 0U;

    jw_raw(&w, "{");
    jw_ki(&w, "uptime_s", (long)(xTaskGetTickCount() / configTICK_RATE_HZ));
    {
        char iso[32];
        bool tv = time_sync_valid();
        jw_kiv(&w, "ts", (long)time_sync_epoch(), tv);
        jw_ks(&w, "time", (tv && time_sync_iso_local(iso, sizeof(iso))) ? iso : "");
    }
    /* environment */
    jw_kfv(&w, "temp_c", s_a.temp_c, 2U, 0U != (a & V33_SHT40));
    jw_kfv(&w, "humidity_pct", s_a.humidity_pct, 1U, 0U != (a & V33_SHT40));
    jw_kfv(&w, "pressure_hpa", s_a.pressure_hpa, 2U, 0U != (a & V33_DPS368));
    jw_kfv(&w, "altitude_m", s_a.altitude_m, 1U, 0U != (a & V33_DPS368));
    /* motion */
    bool imu = (0U != (a & V33_BMI270));
    jw_kfarr(&w, "accel_ms2", s_a.acc, 3U, 3U, imu);
    jw_kfarr(&w, "gyro_dps", s_a.gyr, 3U, 2U, imu);
    jw_kfv(&w, "pitch_deg", s_a.pitch_deg, 1U, imu);
    jw_kfv(&w, "roll_deg", s_a.roll_deg, 1U, imu);
    bool mag = (0U != (a & V33_BMM350));
    jw_kfarr(&w, "mag_ut", s_a.mag, 3U, 1U, mag);
    jw_kfv(&w, "heading_deg", s_a.heading_deg, 1U, mag);
    jw_kiv(&w, "heading_cal", (long)s_a.mag_cal_valid, mag);
    /* base board */
    jw_key(&w, "pots");
    jw_fmt(&w, "[%u,%u,%u,%u]", s_a.pot_raw[0], s_a.pot_raw[1], s_a.pot_raw[2], s_a.pot_raw[3]);
    jw_key(&w, "pots_pct");
    jw_fmt(&w, "[%u,%u,%u,%u]", (s_a.pot_raw[0] * 100U + 2047U) / 4095U,
           (s_a.pot_raw[1] * 100U + 2047U) / 4095U, (s_a.pot_raw[2] * 100U + 2047U) / 4095U,
           (s_a.pot_raw[3] * 100U + 2047U) / 4095U);
    jw_ki(&w, "sw5", (long)s_a.btn_sw5);
    jw_ki(&w, "sw6", (long)s_a.btn_sw6);
    jw_key(&w, "led");
    jw_fmt(&w, "[%u,%u]", s_a.led[0], s_a.led[1]);
    /* CM55 side */
    bool caps = (0U != (b & V55_CAPSENSE));
    jw_kiv(&w, "cap_btn0", (long)s_b.caps_btn0, caps);
    jw_kiv(&w, "cap_btn1", (long)s_b.caps_btn1, caps);
    jw_kiv(&w, "cap_slider", (long)s_b.caps_slider, caps);
    bool radar = (0U != (b & V55_RADAR));
    jw_kiv(&w, "radar_presence", (long)s_b.radar_presence, radar);
    jw_kfv(&w, "radar_motion", s_b.radar_motion, 0U, radar);
    jw_kfv(&w, "radar_energy", s_b.radar_energy, 0U, radar);
    bool mic = (0U != (b & V55_MIC));
    jw_kfv(&w, "sound_dbfs", s_b.mic_dbfs, 1U, mic);
    jw_kfv(&w, "sound_peak_dbfs", s_b.mic_peak_dbfs, 1U, mic);
    jw_kiv(&w, "lcd_page", (long)s_b.ui_page, m55);
    jw_kiv(&w, "rgb_mode", (long)s_b.rgb_mode, m55);
    /* vision summary (details on <base>/vision) */
    bool vis_on = m55 && (VIS_STATE_RUNNING == s_v.state);
    jw_ks(&w, "vision", m55 ? vis_state_name(s_v.state) : "off");
    if (vis_on && (VIS_MODE_DETECT == s_v.mode)) {
        jw_ks(&w, "vision_top", (s_v.n_det > 0U) ? s_v.det[0].label : "");
        jw_ki(&w, "vision_score", (s_v.n_det > 0U) ? (long)s_v.det[0].score : 0L);
        jw_ki(&w, "vision_objects", (long)s_v.n_det);
    } else if (vis_on) {
        jw_ks(&w, "vision_top", (s_v.n_top > 0U) ? s_v.top[0].label : "");
        jw_ki(&w, "vision_score", (s_v.n_top > 0U) ? (long)s_v.top[0].prob : 0L);
        jw_ki(&w, "vision_objects", 0L);
    } else {
        jw_ks(&w, "vision_top", "");
        jw_ki(&w, "vision_score", 0L);
        jw_ki(&w, "vision_objects", 0L);
    }
    /* Modbus points: "mb":{"name":value|null,...} (only when Modbus has points) */
    if (modbus_point_count() > 0U) {
        jw_key(&w, "mb");
        w.len += modbus_values_json(&w.buf[w.len], w.cap - w.len);
    }
    /* on-board AI: label (or "?" below the threshold, null without a model) */
    {
        shm_ai_t ai;
        bool ok = m55 && ai_link_state(&ai);
        for (uint32_t i = 0U; i < AI_SOURCES; i++) {
            char k[20];
            const shm_ai_src_t *s = &ai.src[i];
            bool on = ok && (0U != s->loaded) && (0U != s->runs);
            (void)snprintf(k, sizeof(k), "ai_%s", ai_link_src_name(i));
            jw_key(&w, k);
            if (!on) {
                jw_raw(&w, "null");
            } else {
                char lab[24];
                (void)snprintf(lab, sizeof(lab), "%s", (s->top >= 0) ? s->labels[(uint8_t)s->top & 7U] : "?");
                jw_str(&w, lab);
            }
            (void)snprintf(k, sizeof(k), "ai_%s_score", ai_link_src_name(i));
            jw_kiv(&w, k, on ? (long)s->score : 0L, on);
        }
    }
    /* system */
    jw_ki(&w, "rssi_dbm", (long)s_n.rssi);
    jw_ks(&w, "ip", s_n.sta_ip);
    jw_ki(&w, "heap_free", (long)s_a.heap_free);
    jw_raw(&w, "}");
    (void)xSemaphoreGive(s_lock);
    return w.len;
}

/*============================================================================*
 * flat JSON object -> form string
 *============================================================================*/
static const char *skip_ws(const char *p)
{
    while ((' ' == *p) || ('\t' == *p) || ('\r' == *p) || ('\n' == *p)) {
        p++;
    }
    return p;
}

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    bool   full;
} sb_t;

static void sb_put(sb_t *s, char c)
{
    if ((s->len + 1U) < s->cap) {
        s->buf[s->len++] = c;
        s->buf[s->len] = '\0';
    } else {
        s->full = true;
    }
}

static void sb_enc(sb_t *s, char c)
{
    static const char hx[] = "0123456789ABCDEF";
    bool plain = ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
                 ((c >= '0') && (c <= '9')) || ('-' == c) || ('_' == c) || ('.' == c) || ('~' == c);
    if (plain) {
        sb_put(s, c);
    } else {
        sb_put(s, '%');
        sb_put(s, hx[((unsigned char)c) >> 4]);
        sb_put(s, hx[((unsigned char)c) & 0x0FU]);
    }
}

/* Parse a JSON string starting at the opening quote; emit it URL-encoded. */
static const char *json_string(const char *p, sb_t *s)
{
    if ('"' != *p) {
        return NULL;
    }
    p++;
    while ('"' != *p) {
        char c = *p;
        if ('\0' == c) {
            return NULL;
        }
        if ('\\' == c) {
            p++;
            switch (*p) {
            case 'n':  c = '\n'; break;
            case 't':  c = '\t'; break;
            case 'r':  c = '\r'; break;
            case 'b':  c = '\b'; break;
            case 'f':  c = '\f'; break;
            case 'u':
                for (uint32_t i = 1U; i <= 4U; i++) {
                    if (hexval(p[i]) < 0) {
                        return NULL;
                    }
                }
                c = (char)((hexval(p[3]) << 4) | hexval(p[4]));
                if ((hexval(p[1]) != 0) || (hexval(p[2]) != 0)) {
                    c = '?';                 /* outside Latin-1: not needed here */
                }
                p += 4;
                break;
            case '\0': return NULL;
            default:   c = *p; break;      /* \" \\ \/ */
            }
        }
        sb_enc(s, c);
        p++;
    }
    return p + 1;
}

bool api_json_to_form(const char *in, char *out, size_t cap)
{
    sb_t s = { out, cap, 0U, false };
    if ((NULL == out) || (0U == cap)) {
        return false;
    }
    out[0] = '\0';
    const char *p = skip_ws(in);
    if ('{' != *p) {
        /* already form-encoded (or empty) */
        size_t n = strlen(in);
        if (n >= cap) {
            return false;
        }
        memcpy(out, in, n + 1U);
        return true;
    }
    p = skip_ws(p + 1);
    bool first = true;
    while ('}' != *p) {
        if (!first) {
            if (',' != *p) {
                return false;
            }
            p = skip_ws(p + 1);
        }
        if (!first || (0U != s.len)) {
            sb_put(&s, '&');
        }
        first = false;
        p = json_string(p, &s);                       /* key */
        if (NULL == p) {
            return false;
        }
        p = skip_ws(p);
        if (':' != *p) {
            return false;
        }
        sb_put(&s, '=');
        p = skip_ws(p + 1);
        if ('"' == *p) {
            p = json_string(p, &s);
            if (NULL == p) {
                return false;
            }
        } else if (0 == strncmp(p, "true", 4)) {
            sb_put(&s, '1');
            p += 4;
        } else if (0 == strncmp(p, "false", 5)) {
            sb_put(&s, '0');
            p += 5;
        } else if (0 == strncmp(p, "null", 4)) {
            p += 4;
        } else if (('-' == *p) || ((*p >= '0') && (*p <= '9'))) {
            while (('-' == *p) || ('+' == *p) || ('.' == *p) || ('e' == *p) || ('E' == *p) ||
                   ((*p >= '0') && (*p <= '9'))) {
                sb_put(&s, *p);
                p++;
            }
        } else {
            return false;                             /* nested object / array */
        }
        p = skip_ws(p);
    }
    p = skip_ws(p + 1);
    return ('\0' == *p) && !s.full;
}

/*============================================================================*
 * boot: re-apply what the web page saved
 *============================================================================*/
void api_load_saved(void)
{
    static char out[256];
    const size_t cap = SETTINGS_MAX_LEN + 1U;
    char *buf = malloc(cap);                        /* boot only: not kept */
    if (NULL == buf) {
        return;
    }
    if (settings_get("time", buf, cap) > 0) {
        (void)api_call(API_FROM_BOOT, true, "/api/time", NULL, buf, out, sizeof(out), NULL);
    }
    if (settings_get("mqtt_ca", buf, cap) > 0) {
        (void)mqtt_set_custom_ca(buf, strlen(buf));
    }
    if (settings_get("mqtt", buf, cap) > 0) {
        int code = api_call(API_FROM_BOOT, true, "/api/mqtt", NULL, buf, out, sizeof(out), NULL);
        printf("[CFG] MQTT settings restored (%d)\r\n", code);
    }
    if (settings_get("rules", buf, cap) >= 0) {
        const char *why = rules_set(buf, false);
        printf("[CFG] rules restored%s%s\r\n", (NULL != why) ? ": " : "", (NULL != why) ? why : "");
    }
    if (settings_get("mbpts", buf, cap) >= 0) {
        const char *why = modbus_set_points(buf, false);
        printf("[CFG] Modbus points restored%s%s\r\n", (NULL != why) ? ": " : "", (NULL != why) ? why : "");
    }
    if (settings_get("modbus", buf, cap) > 0) {
        (void)modbus_set_port(buf, false);
    }
    free(buf);
}
