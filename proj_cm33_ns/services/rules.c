/*******************************************************************************
 * rules.c — no-code automation (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "rules.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "api.h"
#include "modbus.h"
#include "app_shared.h"
#include "mqtt_client.h"
#include "settings.h"
#include "time_sync.h"

#define TICK_MS        (250U)
#define TASK_STACK     (1280U)       /* words */
#define TASK_PRIO      (tskIDLE_PRIORITY + 1U)
#define ARG_MAX        (80U)

/*============================================================================*
 * variables
 *============================================================================*/
enum { K_NUM = 0, K_BOOL = 1, K_TEXT = 2 };

typedef struct {
    const char *name;
    const char *label;
    const char *unit;
    uint8_t     kind;
} var_desc_t;

enum {
    V_TEMP, V_RH, V_PRESS, V_HEAD, V_PITCH, V_ROLL, V_ACCEL_G,
    V_POT1, V_POT2, V_POT3, V_POT4, V_SW5, V_SW6,
    V_CAP0, V_CAP1, V_SLIDER, V_PRESENCE, V_MOTION, V_SOUND,
    V_VIS_TOP, V_VIS_SCORE, V_VIS_OBJ,
    V_AI_MOTION, V_AI_MOTION_S, V_AI_SOUND, V_AI_SOUND_S, V_AI_RADAR, V_AI_RADAR_S,
    V_MB1, V_MB2, V_MB3, V_MB4, V_MB5, V_MB6, V_MB7, V_MB8,
    V_RSSI, V_MQTT, V_HOUR, V_MINUTE, V_WDAY, V_UPTIME,
    V_COUNT
};

static const var_desc_t k_vars[V_COUNT] = {
    [V_TEMP]      = { "temp_c",         "Temperature",        "\xC2\xB0" "C", K_NUM },
    [V_RH]        = { "humidity_pct",   "Humidity",           "%",    K_NUM },
    [V_PRESS]     = { "pressure_hpa",   "Pressure",           "hPa",  K_NUM },
    [V_HEAD]      = { "heading_deg",    "Compass heading",    "\xC2\xB0", K_NUM },
    [V_PITCH]     = { "pitch_deg",      "Tilt (pitch)",       "\xC2\xB0", K_NUM },
    [V_ROLL]      = { "roll_deg",       "Tilt (roll)",        "\xC2\xB0", K_NUM },
    [V_ACCEL_G]   = { "accel_g",        "Acceleration (shake)", "g",  K_NUM },
    [V_POT1]      = { "pot1",           "Knob VR1",           "%",    K_NUM },
    [V_POT2]      = { "pot2",           "Knob VR2",           "%",    K_NUM },
    [V_POT3]      = { "pot3",           "Knob VR3",           "%",    K_NUM },
    [V_POT4]      = { "pot4",           "Knob VR4",           "%",    K_NUM },
    [V_SW5]       = { "sw5",            "Button SW5",         "",     K_BOOL },
    [V_SW6]       = { "sw6",            "Button SW6",         "",     K_BOOL },
    [V_CAP0]      = { "cap_btn0",       "CapSense button 0",  "",     K_BOOL },
    [V_CAP1]      = { "cap_btn1",       "CapSense button 1",  "",     K_BOOL },
    [V_SLIDER]    = { "cap_slider",     "CapSense slider",    "",     K_NUM },
    [V_PRESENCE]  = { "radar_presence", "Radar: someone there", "",   K_BOOL },
    [V_MOTION]    = { "radar_motion",   "Radar motion",       "",     K_NUM },
    [V_SOUND]     = { "sound_dbfs",     "Sound level",        "dBFS", K_NUM },
    [V_VIS_TOP]   = { "vision_top",     "Camera sees",        "",     K_TEXT },
    [V_VIS_SCORE] = { "vision_score",   "Camera confidence",  "%",    K_NUM },
    [V_VIS_OBJ]   = { "vision_objects", "Objects detected",   "",     K_NUM },
    [V_AI_MOTION]   = { "ai_motion",       "AI: motion",          "",  K_TEXT },
    [V_AI_MOTION_S] = { "ai_motion_score", "AI: motion confidence", "%", K_NUM },
    [V_AI_SOUND]    = { "ai_sound",        "AI: sound",           "",  K_TEXT },
    [V_AI_SOUND_S]  = { "ai_sound_score",  "AI: sound confidence", "%",  K_NUM },
    [V_AI_RADAR]    = { "ai_radar",        "AI: radar",           "",  K_TEXT },
    [V_AI_RADAR_S]  = { "ai_radar_score",  "AI: radar confidence", "%",  K_NUM },
    /* label replaced by the point's name in rules_json() */
    [V_MB1] = { "mb1", "Modbus 1", "", K_NUM }, [V_MB2] = { "mb2", "Modbus 2", "", K_NUM },
    [V_MB3] = { "mb3", "Modbus 3", "", K_NUM }, [V_MB4] = { "mb4", "Modbus 4", "", K_NUM },
    [V_MB5] = { "mb5", "Modbus 5", "", K_NUM }, [V_MB6] = { "mb6", "Modbus 6", "", K_NUM },
    [V_MB7] = { "mb7", "Modbus 7", "", K_NUM }, [V_MB8] = { "mb8", "Modbus 8", "", K_NUM },
    [V_RSSI]      = { "rssi_dbm",       "Wi-Fi signal",       "dBm",  K_NUM },
    [V_MQTT]      = { "mqtt_connected", "MQTT connected",     "",     K_BOOL },
    [V_HOUR]      = { "hour",           "Time: hour",         "",     K_NUM },
    [V_MINUTE]    = { "minute",         "Time: minute",       "",     K_NUM },
    [V_WDAY]      = { "weekday",        "Day (0 = Sunday)",   "",     K_NUM },
    [V_UPTIME]    = { "uptime_s",       "Uptime",             "s",    K_NUM },
};

typedef struct {
    shm_cm33_sensors_t a;
    shm_cm55_sensors_t b;
    shm_vision_t       v;
    shm_net_t          n;
    shm_ai_t           ai;
    uint8_t            mqtt_state;
    bool               m55;
    bool               mb_ok[8];
    float              mb[8];
    bool               time_ok;
    time_local_t       t;
} snap_t;

typedef struct {
    bool        ok;
    float       num;
    const char *txt;
} val_t;

static void take_snapshot(snap_t *s)
{
    app_shared_t *shm = app_shm();
    (void)shm_read(&shm->s33, &s->a, sizeof(s->a));
    (void)shm_read(&shm->s55, &s->b, sizeof(s->b));
    (void)shm_read(&shm->vision, &s->v, sizeof(s->v));
    (void)shm_read(&shm->net, &s->n, sizeof(s->n));
    for (uint32_t i = 0U; i < 8U; i++) {
        s->mb_ok[i] = modbus_point_value(i, &s->mb[i]);
    }
    if (!shm_read(&shm->ai, &s->ai, sizeof(s->ai))) {
        s->ai.alive = 0U;
    }
    for (uint32_t i = 0U; i < AI_SOURCES; i++) {
        for (uint32_t k = 0U; k < AI_SHM_LABELS; k++) {
            s->ai.src[i].labels[k][sizeof(s->ai.src[i].labels[k]) - 1U] = '\0';
        }
    }
    s->v.det[0].label[sizeof(s->v.det[0].label) - 1U] = '\0';
    s->v.top[0].label[sizeof(s->v.top[0].label) - 1U] = '\0';
    s->mqtt_state = shm->mqtt.state;
    s->m55 = (0U != shm->cm55_ready);
    s->time_ok = time_sync_local(&s->t);
}

static bool var_get(uint32_t id, const snap_t *s, val_t *v)
{
    uint32_t a = s->a.valid;
    uint32_t b = s->m55 ? s->b.valid : 0U;
    bool vis = s->m55 && (VIS_STATE_RUNNING == s->v.state);
    v->ok = true;
    v->txt = "";
    switch (id) {
    case V_TEMP:     v->num = s->a.temp_c;       v->ok = (0U != (a & V33_SHT40));  break;
    case V_RH:       v->num = s->a.humidity_pct; v->ok = (0U != (a & V33_SHT40));  break;
    case V_PRESS:    v->num = s->a.pressure_hpa; v->ok = (0U != (a & V33_DPS368)); break;
    case V_HEAD:     v->num = s->a.heading_deg;  v->ok = (0U != (a & V33_BMM350)); break;
    case V_PITCH:    v->num = s->a.pitch_deg;    v->ok = (0U != (a & V33_BMI270)); break;
    case V_ROLL:     v->num = s->a.roll_deg;     v->ok = (0U != (a & V33_BMI270)); break;
    case V_ACCEL_G:
        v->num = sqrtf((s->a.acc[0] * s->a.acc[0]) + (s->a.acc[1] * s->a.acc[1]) +
                       (s->a.acc[2] * s->a.acc[2])) / 9.80665f;
        v->ok = (0U != (a & V33_BMI270));
        break;
    case V_POT1: case V_POT2: case V_POT3: case V_POT4:
        v->num = (float)s->a.pot_raw[id - V_POT1] * 100.0f / 4095.0f;
        v->ok = (0U != (a & V33_POTS));
        break;
    case V_SW5:      v->num = (float)s->a.btn_sw5; v->ok = (0U != (a & V33_BUTTONS)); break;
    case V_SW6:      v->num = (float)s->a.btn_sw6; v->ok = (0U != (a & V33_BUTTONS)); break;
    case V_CAP0:     v->num = (float)s->b.caps_btn0;   v->ok = (0U != (b & V55_CAPSENSE)); break;
    case V_CAP1:     v->num = (float)s->b.caps_btn1;   v->ok = (0U != (b & V55_CAPSENSE)); break;
    case V_SLIDER:   v->num = (float)s->b.caps_slider; v->ok = (0U != (b & V55_CAPSENSE)); break;
    case V_PRESENCE: v->num = (float)s->b.radar_presence; v->ok = (0U != (b & V55_RADAR)); break;
    case V_MOTION:   v->num = s->b.radar_motion;   v->ok = (0U != (b & V55_RADAR)); break;
    case V_SOUND:    v->num = s->b.mic_dbfs;       v->ok = (0U != (b & V55_MIC)); break;
    case V_VIS_TOP:
        v->txt = !vis ? "" : (VIS_MODE_DETECT == s->v.mode) ?
                 ((s->v.n_det > 0U) ? s->v.det[0].label : "") :
                 ((s->v.n_top > 0U) ? s->v.top[0].label : "");
        v->num = 0.0f;
        break;
    case V_VIS_SCORE:
        v->num = !vis ? 0.0f : (VIS_MODE_DETECT == s->v.mode) ?
                 ((s->v.n_det > 0U) ? (float)s->v.det[0].score : 0.0f) :
                 ((s->v.n_top > 0U) ? (float)s->v.top[0].prob : 0.0f);
        break;
    case V_VIS_OBJ:  v->num = (vis && (VIS_MODE_DETECT == s->v.mode)) ? (float)s->v.n_det : 0.0f; break;
    case V_AI_MOTION: case V_AI_SOUND: case V_AI_RADAR: {
        const shm_ai_src_t *a = &s->ai.src[(id - V_AI_MOTION) / 2U];
        v->ok = s->m55 && (0U != s->ai.alive) && (0U != a->loaded) && (0U != a->runs);
        v->txt = !v->ok ? "" : ((a->top >= 0) && (a->top < (int8_t)AI_SHM_LABELS)) ? a->labels[(uint8_t)a->top] : "?";
        v->num = 0.0f;
        break;
    }
    case V_AI_MOTION_S: case V_AI_SOUND_S: case V_AI_RADAR_S: {
        const shm_ai_src_t *a = &s->ai.src[(id - V_AI_MOTION) / 2U];
        v->ok = s->m55 && (0U != s->ai.alive) && (0U != a->loaded) && (0U != a->runs);
        v->num = (float)a->score;
        break;
    }
    case V_MB1: case V_MB2: case V_MB3: case V_MB4: case V_MB5: case V_MB6: case V_MB7: case V_MB8:
        v->ok = s->mb_ok[id - V_MB1];
        v->num = s->mb[id - V_MB1];
        break;
    case V_RSSI:     v->num = (float)s->n.rssi; v->ok = (NET_STATE_CONNECTED == s->n.state); break;
    case V_MQTT:     v->num = (MQTT_STATE_CONNECTED == s->mqtt_state) ? 1.0f : 0.0f; break;
    case V_HOUR:     v->num = (float)s->t.hour;   v->ok = s->time_ok && time_sync_valid(); break;
    case V_MINUTE:   v->num = (float)s->t.minute; v->ok = s->time_ok && time_sync_valid(); break;
    case V_WDAY:     v->num = (float)s->t.wday;   v->ok = s->time_ok && time_sync_valid(); break;
    case V_UPTIME:   v->num = (float)(xTaskGetTickCount() / configTICK_RATE_HZ); break;
    default:         v->ok = false; break;
    }
    if ((K_NUM == k_vars[id < V_COUNT ? id : 0].kind) && (v->num != v->num)) {
        v->ok = false;                                     /* NaN */
    }
    return v->ok;
}

static int var_find(const char *name)
{
    for (uint32_t i = 0U; i < V_COUNT; i++) {
        if (0 == strcmp(name, k_vars[i].name)) {
            return (int)i;
        }
    }
    return -1;
}

/*============================================================================*
 * rules
 *============================================================================*/
enum { OP_GT, OP_LT, OP_GE, OP_LE, OP_EQ, OP_NE, OP_COUNT };
static const char *const k_ops[OP_COUNT] = { "gt", "lt", "ge", "le", "eq", "ne" };

enum { A_NONE, A_LED, A_RGB, A_TOAST, A_PAGE, A_MQTT, A_VISION, A_COMPASS, A_MODBUS, A_COUNT };
static const char *const k_acts[A_COUNT] = { "", "led", "rgb", "toast", "page", "mqtt", "vision", "compass", "modbus" };

typedef struct {
    uint8_t type;
    char    arg[ARG_MAX];
} action_t;

typedef struct {
    uint8_t  var;
    uint8_t  op;
    float    value;
    char     text[24];            /* as typed; compared as text for text variables */
} cond_t;

typedef struct {
    char     name[24];
    bool     en;
    cond_t   c[2];                /* c[1] used when has2: IF c[0] AND c[1] */
    bool     has2;
    uint16_t hold_s;
    uint16_t cool_s;
    action_t act[2];
    action_t els;
    /* live */
    bool     cond;
    bool     active;
    uint32_t since_ms;
    uint32_t last_ms;
    uint32_t fires;
} rule_t;

static rule_t            s_rules[RULES_MAX];
static uint32_t          s_count;
static SemaphoreHandle_t s_lock;
static char              s_last_err[64];

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static int find_str(const char *const *tab, uint32_t n, const char *s)
{
    for (uint32_t i = 0U; i < n; i++) {
        if (0 == strcmp(tab[i], s)) {
            return (int)i;
        }
    }
    return -1;
}

/* Cut a string back to the last whole UTF-8 character (Thai is 3 bytes each,
 * so a byte limit can land inside one). */
static void utf8_trim(char *s)
{
    size_t n = strlen(s);
    size_t i = n;
    while ((i > 0U) && (0x80U == ((unsigned char)s[i - 1U] & 0xC0U))) {
        i--;                                            /* continuation bytes */
    }
    if (i > 0U) {
        unsigned char lead = (unsigned char)s[i - 1U];
        size_t need = (lead >= 0xF0U) ? 4U : (lead >= 0xE0U) ? 3U : (lead >= 0xC0U) ? 2U : 1U;
        if ((n - (i - 1U)) < need) {
            s[i - 1U] = '\0';                           /* incomplete last character */
        }
    }
}

static bool parse_action(const char *line, const char *k, const char *kx, action_t *a)
{
    char t[12];
    a->type = A_NONE;
    a->arg[0] = '\0';
    if (!api_form_get(line, k, t, sizeof(t)) || ('\0' == t[0])) {
        return true;
    }
    int i = find_str(k_acts, A_COUNT, t);
    if (i <= 0) {
        return false;
    }
    a->type = (uint8_t)i;
    (void)api_form_get(line, kx, a->arg, sizeof(a->arg));
    utf8_trim(a->arg);
    return true;
}

static const char *parse_cond(const char *line, const char *ki, const char *ko, const char *kv, cond_t *c)
{
    char b[32];
    if (!api_form_get(line, ki, b, sizeof(b))) {
        return (0 == strcmp(ki, "if")) ? "missing if=" : "missing if2=";
    }
    int v = var_find(b);
    if (v < 0) {
        return "unknown variable";
    }
    c->var = (uint8_t)v;
    if (!api_form_get(line, ko, b, sizeof(b))) {
        return (0 == strcmp(ko, "op")) ? "missing op=" : "missing op2=";
    }
    int op = find_str(k_ops, OP_COUNT, b);
    if (op < 0) {
        return "op must be gt lt ge le eq ne";
    }
    c->op = (uint8_t)op;
    if (!api_form_get(line, kv, c->text, sizeof(c->text))) {
        return (0 == strcmp(kv, "v")) ? "missing v=" : "missing v2=";
    }
    if (K_TEXT == k_vars[v].kind) {
        if ((OP_EQ != op) && (OP_NE != op)) {
            return "text compares with eq or ne only";
        }
    } else {
        char *end = NULL;
        c->value = strtof(c->text, &end);
        if ((end == c->text) || ('\0' != *end)) {
            return "v must be a number";
        }
    }
    return NULL;
}

static const char *parse_line(const char *line, rule_t *r)
{
    char b[32];
    memset(r, 0, sizeof(*r));
    if (!api_form_get(line, "name", r->name, sizeof(r->name)) || ('\0' == r->name[0])) {
        (void)snprintf(r->name, sizeof(r->name), "rule");
    }
    utf8_trim(r->name);
    r->en = !api_form_get(line, "en", b, sizeof(b)) || (0 != strcmp(b, "0"));
    const char *why = parse_cond(line, "if", "op", "v", &r->c[0]);
    if (NULL != why) {
        return why;
    }
    r->has2 = api_form_get(line, "if2", b, sizeof(b)) && ('\0' != b[0]);
    if (r->has2) {
        why = parse_cond(line, "if2", "op2", "v2", &r->c[1]);
        if (NULL != why) {
            return why;
        }
    }
    r->hold_s = api_form_get(line, "hold", b, sizeof(b)) ? (uint16_t)strtoul(b, NULL, 10) : 0U;
    r->cool_s = api_form_get(line, "cool", b, sizeof(b)) ? (uint16_t)strtoul(b, NULL, 10) : 0U;
    if (!parse_action(line, "a1", "a1x", &r->act[0]) || !parse_action(line, "a2", "a2x", &r->act[1]) ||
        !parse_action(line, "e1", "e1x", &r->els)) {
        return "unknown action";
    }
    if ((A_NONE == r->act[0].type) && (A_NONE == r->act[1].type) && (A_NONE == r->els.type)) {
        return "no action";
    }
    return NULL;
}

const char *rules_set(const char *text, bool save)
{
    static char line[512];
    rule_t *tmp = malloc(sizeof(rule_t) * RULES_MAX);    /* parse aside, swap on success */
    if (NULL == tmp) {
        return "out of memory";
    }
    uint32_t n = 0U;
    const char *p = text;
    uint32_t lineno = 0U;
    while ('\0' != *p) {
        const char *e = strchr(p, '\n');
        size_t len = (NULL != e) ? (size_t)(e - p) : strlen(p);
        const char *next = (NULL != e) ? (e + 1) : (p + len);
        lineno++;
        if ((len > 0U) && ('\r' == p[len - 1U])) {
            len--;
        }
        if ((len > 0U) && ('#' != p[0])) {
            if (len >= sizeof(line)) {
                (void)snprintf(s_last_err, sizeof(s_last_err), "line %lu too long", (unsigned long)lineno);
                free(tmp);
                return s_last_err;
            }
            if (n >= RULES_MAX) {
                (void)snprintf(s_last_err, sizeof(s_last_err), "at most %u rules", (unsigned)RULES_MAX);
                free(tmp);
                return s_last_err;
            }
            memcpy(line, p, len);
            line[len] = '\0';
            const char *why = parse_line(line, &tmp[n]);
            if (NULL != why) {
                (void)snprintf(s_last_err, sizeof(s_last_err), "line %lu: %s", (unsigned long)lineno, why);
                free(tmp);
                return s_last_err;
            }
            n++;
        }
        p = next;
    }
    if (NULL != s_lock) {
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    memcpy(s_rules, tmp, sizeof(rule_t) * n);
    s_count = n;
    free(tmp);
    if (NULL != s_lock) {
        (void)xSemaphoreGive(s_lock);
    }
    if (save) {
        (void)settings_put("rules", text, strlen(text));
    }
    return NULL;
}

/*============================================================================*
 * actions
 *============================================================================*/
static void fmt_val(char *out, size_t cap, uint32_t id, const val_t *v)
{
    if (!v->ok) {
        (void)snprintf(out, cap, "--");
    } else if (K_TEXT == k_vars[id].kind) {
        (void)snprintf(out, cap, "%s", v->txt);
    } else {
        float x = v->num;
        long ip = (long)x;
        long fp = (long)(fabsf(x - (float)ip) * 10.0f + 0.5f);
        if (fp >= 10) {
            ip += (x < 0.0f) ? -1 : 1;
            fp = 0;
        }
        if (0 == fp) {
            (void)snprintf(out, cap, "%ld", ip);              /* 87, not 87.0 */
        } else {
            (void)snprintf(out, cap, "%s%ld.%ld", ((x < 0.0f) && (0 == ip)) ? "-" : "", ip, fp);
        }
    }
}

/* "{temp_c}" -> "27.4" */
static void expand(const char *in, char *out, size_t cap, const snap_t *s)
{
    size_t o = 0U;
    while (('\0' != *in) && (o + 1U < cap)) {
        if ('{' == *in) {
            const char *e = strchr(in, '}');
            char name[24];
            size_t l = (NULL != e) ? (size_t)(e - in - 1) : 0U;
            if ((NULL != e) && (l < sizeof(name))) {
                memcpy(name, in + 1, l);
                name[l] = '\0';
                int id = var_find(name);
                if (id >= 0) {
                    val_t v;
                    char b[24];
                    (void)var_get((uint32_t)id, s, &v);
                    fmt_val(b, sizeof(b), (uint32_t)id, &v);
                    for (const char *q = b; ('\0' != *q) && (o + 1U < cap); q++) {
                        out[o++] = *q;
                    }
                    in = e + 1;
                    continue;
                }
            }
        }
        out[o++] = *in++;
    }
    out[o] = '\0';
}

static void run_action(const char *rule_name, const action_t *a, const snap_t *s)
{
    static char form[160];
    static char text[128];
    static char resp[256];
    const char *path = NULL;
    switch (a->type) {
    case A_LED:     path = "/api/led";    (void)snprintf(form, sizeof(form), "%s", a->arg); break;
    case A_RGB:     path = "/api/rgb";    (void)snprintf(form, sizeof(form), "%s", a->arg); break;
    case A_VISION:  path = "/api/vision"; (void)snprintf(form, sizeof(form), "%s", a->arg); break;
    case A_COMPASS: path = "/api/compass/reset"; form[0] = '\0'; break;
    case A_MODBUS:  path = "/api/modbus/write"; (void)snprintf(form, sizeof(form), "%s", a->arg); break;
    case A_PAGE:
        path = "/api/lcd";
        (void)snprintf(form, sizeof(form), "page=%s", a->arg);
        break;
    case A_TOAST:
        expand(a->arg, text, sizeof(text), s);
        path = "/api/lcd";
        (void)api_form_add(form, sizeof(form), 0U, "toast", text);
        break;
    case A_MQTT:
        expand(('\0' != a->arg[0]) ? a->arg : rule_name, text, sizeof(text), s);
        (void)mqtt_event(rule_name, text);
        return;
    default:
        return;
    }
    (void)api_call(API_FROM_RULE, true, path, NULL, form, resp, sizeof(resp), NULL);
}

static bool compare(const cond_t *r, const val_t *v)
{
    if (!v->ok) {
        return false;
    }
    if (K_TEXT == k_vars[r->var].kind) {
        bool eq = (0 == strcmp(v->txt, r->text));
        return (OP_EQ == r->op) ? eq : !eq;
    }
    float x = v->num;
    float y = r->value;
    switch (r->op) {
    case OP_GT: return x > y;
    case OP_LT: return x < y;
    case OP_GE: return x >= y;
    case OP_LE: return x <= y;
    case OP_EQ: return fabsf(x - y) < 0.0001f;
    default:    return fabsf(x - y) >= 0.0001f;
    }
}

typedef struct {
    char     name[24];
    action_t a;
} pending_t;

/* One evaluation pass at time t (ms): updates rule state and fills todo with
 * the actions to run. Returns how many. Call with s_lock held. */
static uint32_t rules_eval(const snap_t *snap, uint32_t t, pending_t *todo, uint32_t cap)
{
    uint32_t nt = 0U;
    for (uint32_t i = 0U; i < s_count; i++) {
        rule_t *r = &s_rules[i];
        if (!r->en) {
            continue;
        }
        val_t v;
        (void)var_get(r->c[0].var, snap, &v);
        bool c = compare(&r->c[0], &v);
        if (c && r->has2) {
            (void)var_get(r->c[1].var, snap, &v);
            c = compare(&r->c[1], &v);
        }
        if (c && !r->cond) {
            r->since_ms = t;
        }
        r->cond = c;
        if (c && !r->active && ((nt + 2U) <= cap) &&
            ((t - r->since_ms) >= ((uint32_t)r->hold_s * 1000U)) &&
            ((0U == r->fires) || ((t - r->last_ms) >= ((uint32_t)r->cool_s * 1000U)))) {
            r->active = true;
            r->last_ms = t;
            r->fires++;
            printf("[RULE] %s fired\r\n", r->name);
            for (uint32_t k = 0U; k < 2U; k++) {
                if (A_NONE != r->act[k].type) {
                    memcpy(todo[nt].name, r->name, sizeof(todo[nt].name));
                    todo[nt++].a = r->act[k];
                }
            }
        } else if (!c && r->active && (nt < cap)) {
            r->active = false;
            if (A_NONE != r->els.type) {
                memcpy(todo[nt].name, r->name, sizeof(todo[nt].name));
                todo[nt++].a = r->els;
            }
        }
    }
    return nt;
}

static void rules_task(void *arg)
{
    (void)arg;
    static snap_t snap;
    static pending_t todo[RULES_MAX + 4U];     /* more firings wait for the next tick */
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TICK_MS));
        take_snapshot(&snap);
        /* Decide under the lock, act after it: actions go through the API
         * lock, and the web page takes the API lock before this one. */
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
        uint32_t nt = rules_eval(&snap, now_ms(), todo, (uint32_t)(sizeof(todo) / sizeof(todo[0])));
        (void)xSemaphoreGive(s_lock);
        for (uint32_t k = 0U; k < nt; k++) {
            run_action(todo[k].name, &todo[k].a, &snap);
        }
    }
}

bool rules_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    return (NULL != s_lock) &&
           (pdPASS == xTaskCreate(rules_task, "rules", TASK_STACK, NULL, TASK_PRIO, NULL));
}

/*============================================================================*
 * JSON for the web page
 *============================================================================*/
typedef struct {
    char  *b;
    size_t cap;
    size_t n;
} out_t;

static void put(out_t *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void put(out_t *o, const char *fmt, ...)
{
    if (o->n >= o->cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(&o->b[o->n], o->cap - o->n, fmt, ap);
    va_end(ap);
    if (k > 0) {
        o->n += (size_t)k;
        if (o->n >= o->cap) {
            o->n = o->cap - 1U;
        }
    }
}

static void put_str(out_t *o, const char *s)
{
    put(o, "\"");
    for (; '\0' != *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (('"' == c) || ('\\' == c)) {
            put(o, "\\%c", c);
        } else if (c < 0x20U) {
            put(o, "\\u%04x", c);
        } else {
            put(o, "%c", c);
        }
    }
    put(o, "\"");
}

static void put_action(out_t *o, const char *k, const action_t *a)
{
    put(o, ",\"%s\":", k);
    put_str(o, k_acts[a->type]);
    put(o, ",\"%sx\":", k);
    put_str(o, a->arg);
}

size_t rules_json(char *buf, size_t cap)
{
    out_t o = { buf, cap, 0U };
    static snap_t snap;
    take_snapshot(&snap);
    uint32_t t = now_ms();
    put(&o, "{\"max\":%u,\"rules\":[", (unsigned)RULES_MAX);
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    for (uint32_t i = 0U; i < s_count; i++) {
        const rule_t *r = &s_rules[i];
        put(&o, "%s{\"name\":", (0U == i) ? "" : ",");
        put_str(&o, r->name);
        put(&o, ",\"en\":%s,\"if\":\"%s\",\"op\":\"%s\",\"v\":", r->en ? "true" : "false",
            k_vars[r->c[0].var].name, k_ops[r->c[0].op]);
        put_str(&o, r->c[0].text);
        put(&o, ",\"if2\":\"%s\",\"op2\":\"%s\",\"v2\":", r->has2 ? k_vars[r->c[1].var].name : "",
            r->has2 ? k_ops[r->c[1].op] : "");
        put_str(&o, r->has2 ? r->c[1].text : "");
        put(&o, ",\"hold\":%u,\"cool\":%u", (unsigned)r->hold_s, (unsigned)r->cool_s);
        put_action(&o, "a1", &r->act[0]);
        put_action(&o, "a2", &r->act[1]);
        put_action(&o, "e1", &r->els);
        put(&o, ",\"cond\":%s,\"active\":%s,\"fires\":%lu,\"ago_s\":%ld}", r->cond ? "true" : "false",
            r->active ? "true" : "false", (unsigned long)r->fires,
            (0U == r->fires) ? -1L : (long)((t - r->last_ms) / 1000U));
    }
    (void)xSemaphoreGive(s_lock);
    put(&o, "],\"vars\":[");
    for (uint32_t i = 0U; i < V_COUNT; i++) {
        val_t v;
        char b[24];
        (void)var_get(i, &snap, &v);
        fmt_val(b, sizeof(b), i, &v);
        put(&o, "%s{\"n\":\"%s\",\"l\":", (0U == i) ? "" : ",", k_vars[i].name);
        if ((i >= V_MB1) && (i <= V_MB8) && ('\0' != modbus_point_name(i - V_MB1)[0])) {
            char l[40];
            (void)snprintf(l, sizeof(l), "Modbus: %s", modbus_point_name(i - V_MB1));
            put_str(&o, l);
        } else {
            put_str(&o, k_vars[i].label);
        }
        put(&o, ",\"u\":");
        put_str(&o, k_vars[i].unit);
        put(&o, ",\"k\":\"%s\",\"now\":", (K_TEXT == k_vars[i].kind) ? "text" :
            (K_BOOL == k_vars[i].kind) ? "bool" : "num");
        put_str(&o, b);
        put(&o, "}");
    }
    put(&o, "],\"actions\":[\"led\",\"rgb\",\"toast\",\"page\",\"mqtt\",\"vision\",\"compass\"]}");
    return o.n;
}
