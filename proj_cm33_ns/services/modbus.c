/*******************************************************************************
 * modbus.c — Modbus RTU master on the RS-485 port (CM33)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "modbus.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "api.h"
#include "rs485.h"
#include "settings.h"

#define TASK_STACK      (1024U)
#define TASK_PRIO       (tskIDLE_PRIORITY + 2U)
#define LOG_LEN         (12U)
#define LOG_BYTES       (24U)
#define SCAN_FOUND_MAX  (32U)
#define REOPEN_MS       (5000U)

typedef struct {
    bool     en;
    uint32_t baud;
    char     parity;
    uint8_t  stop;
    uint16_t tmo;
    bool     mqttw;
} port_t;

typedef struct {
    char      name[MB_NAME_LEN];
    char      unit[8];
    uint8_t   slave, fc;
    uint16_t  addr;
    mb_type_t type;
    float     scale;
    uint16_t  every_s;
} point_t;

typedef struct {
    bool     ok;              /* last poll answered                 */
    bool     ever;            /* answered at least once             */
    double   v;
    int      err;
    uint32_t t_ms;            /* last answer                        */
    uint32_t next_ms;         /* next poll due                      */
    uint32_t polls, fails;
} pval_t;

typedef struct {
    uint32_t t_ms;
    char     dir;             /* 'T' sent, 'R' received             */
    uint8_t  n, shown;
    uint8_t  b[LOG_BYTES];
} logent_t;

static SemaphoreHandle_t s_lock, s_done;
static TaskHandle_t      s_task;
static port_t   s_port = { false, 9600U, 'N', 1U, 300U, false };
static bool     s_port_changed = true;
static point_t  s_pt[MB_POINTS_MAX];
static pval_t   s_pv[MB_POINTS_MAX];
static uint32_t s_npt;
static char     s_status[96] = "off";
static int      s_echo = -1;                      /* -1 unknown, 0 no, 1 yes */
static struct { uint32_t tx, ok, timeout, crc, exc, other; } s_st;
static logent_t s_log[LOG_LEN];
static uint32_t s_log_n;

/* manual request mailbox (web page tools) */
static volatile bool s_req_pending;
static mb_req_t s_req;
static mb_res_t s_res;
static uint8_t  s_req_tx[MB_FRAME_MAX], s_req_rx[MB_FRAME_MAX];
static size_t   s_req_txn, s_req_rxn;

static struct {
    bool     running;
    uint8_t  from, to, cur, fc;
    uint16_t addr;
    uint32_t nfound;
    struct { uint8_t slave; int8_t err; } found[SCAN_FOUND_MAX];
} s_scan;

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void lock(void)
{
    if (NULL != s_lock) {
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    }
}

static void unlock(void)
{
    if (NULL != s_lock) {
        (void)xSemaphoreGive(s_lock);
    }
}

/*============================================================================*
 * formatting
 *============================================================================*/
void modbus_fmt_num(char *out, size_t cap, double v)
{
    if (!(v == v)) {
        (void)snprintf(out, cap, "null");
        return;
    }
    bool neg = v < 0.0;
    double a = neg ? -v : v;
    if (a >= 1e12) {
        (void)snprintf(out, cap, "%s%lu000000", neg ? "-" : "", (unsigned long)(a / 1e6));
        return;
    }
    unsigned long long ip = (unsigned long long)a;
    unsigned long frac = (unsigned long)(((a - (double)ip) * 1000.0) + 0.5);
    if (frac >= 1000UL) {
        ip++;
        frac -= 1000UL;
    }
    if (0UL == frac) {
        (void)snprintf(out, cap, "%s%llu", (neg && (0ULL != ip)) ? "-" : "", ip);
        return;
    }
    char f[8];
    (void)snprintf(f, sizeof(f), "%03u", (unsigned)(frac % 1000UL));
    for (int i = 2; (i > 0) && ('0' == f[i]); i--) {
        f[i] = '\0';
    }
    (void)snprintf(out, cap, "%s%llu.%s", neg ? "-" : "", ip, f);
}

typedef struct { char *p; size_t cap, n; } out_t;

static void put(out_t *o, const char *fmt, ...)
{
    if (o->n >= o->cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(&o->p[o->n], o->cap - o->n, fmt, ap);
    va_end(ap);
    if (k > 0) {
        o->n += ((size_t)k < (o->cap - o->n)) ? (size_t)k : (o->cap - o->n - 1U);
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

static void put_num(out_t *o, double v)
{
    char b[32];
    modbus_fmt_num(b, sizeof(b), v);
    put(o, "%s", b);
}

static void hex(char *out, size_t cap, const uint8_t *b, size_t n)
{
    size_t k = 0U;
    out[0] = '\0';
    for (size_t i = 0U; (i < n) && ((k + 4U) < cap); i++) {
        k += (size_t)snprintf(&out[k], cap - k, (0U == i) ? "%02X" : " %02X", b[i]);
    }
}

/*============================================================================*
 * one transaction
 *============================================================================*/
static void log_frame(char dir, const uint8_t *b, size_t n)
{
    logent_t *e = &s_log[s_log_n % LOG_LEN];
    e->t_ms = now_ms();
    e->dir = dir;
    e->n = (uint8_t)((n > 255U) ? 255U : n);
    e->shown = (uint8_t)((n > LOG_BYTES) ? LOG_BYTES : n);
    memcpy(e->b, b, e->shown);
    s_log_n++;
}

/* Called by the task only (owns the port). */
static int transact(const mb_req_t *rq, mb_res_t *res, uint8_t *tx, size_t *txn, uint8_t *rx, size_t *rxn)
{
    size_t expect = 0U;
    *txn = mb_build(rq, tx, MB_FRAME_MAX, &expect);
    *rxn = 0U;
    memset(res, 0, sizeof(*res));
    if (0U == *txn) {
        return res->err = MB_E_ARG;
    }
    if (!rs485_is_open()) {
        return res->err = MB_E_PORT;
    }
    bool echo = false;
    int got = rs485_xfer(tx, *txn, rx, MB_FRAME_MAX, expect,
                         (0U == rq->slave) ? 5U : s_port.tmo, &echo);
    lock();
    s_st.tx++;
    log_frame('T', tx, *txn);
    s_echo = echo ? 1 : 0;
    if (got > 0) {
        log_frame('R', rx, (size_t)got);
    }
    unlock();
    if (got < 0) {
        return res->err = MB_E_PORT;
    }
    *rxn = (size_t)got;
    if (0U == rq->slave) {
        return res->err = 0;                     /* broadcast: nobody answers */
    }
    int err = mb_parse(rq, rx, (size_t)got, res);
    if ((MB_E_TIMEOUT == err) && !echo) {
        err = res->err = MB_E_ECHO;
    }
    lock();
    if (0 == err) {
        s_st.ok++;
    } else if ((MB_E_TIMEOUT == err) || (MB_E_ECHO == err)) {
        s_st.timeout++;
    } else if (MB_E_CRC == err) {
        s_st.crc++;
    } else if (err > 0) {
        s_st.exc++;
    } else {
        s_st.other++;
    }
    unlock();
    return err;
}

static void gap(void)
{
    uint32_t ms = ((rs485_char_us() * 4U) / 1000U) + 2U;   /* > 3.5 characters */
    vTaskDelay(pdMS_TO_TICKS((ms < 5U) ? 5U : ms));
}

static void poll_point(uint32_t i)
{
    lock();
    point_t p = s_pt[i];
    unlock();
    mb_req_t rq;
    memset(&rq, 0, sizeof(rq));
    rq.slave = p.slave;
    rq.fc = p.fc;
    rq.addr = p.addr;
    rq.count = mb_type_regs(p.type);
    mb_res_t res;
    uint8_t tx[MB_FRAME_MAX], rx[MB_FRAME_MAX];
    size_t txn, rxn;
    int err = transact(&rq, &res, tx, &txn, rx, &rxn);
    double v = 0.0;
    bool ok = (0 == err) && mb_decode(p.type, res.regs, res.n, &v);
    lock();
    if (i < s_npt) {                              /* points may have changed meanwhile */
        pval_t *pv = &s_pv[i];
        pv->polls++;
        pv->ok = ok;
        pv->err = ok ? 0 : ((0 == err) ? MB_E_LEN : err);
        if (ok) {
            pv->v = v * (double)p.scale;
            pv->t_ms = now_ms();
            pv->ever = true;
        } else {
            pv->fails++;
        }
    }
    unlock();
}

/*============================================================================*
 * task
 *============================================================================*/
static uint32_t s_reopen_at;

/* one pass of the task (separate so the PC tests can drive it) */
static void mb_step(void)
{
    uint32_t reopen_at = s_reopen_at;
    do {
        lock();
        port_t pc = s_port;
        bool changed = s_port_changed;
        s_port_changed = false;
        unlock();

        if (!pc.en) {
            if (rs485_is_open()) {
                rs485_close();
            }
            lock();
            (void)snprintf(s_status, sizeof(s_status), "off");
            s_echo = -1;
            unlock();
            if (s_req_pending) {
                s_res.err = MB_E_PORT;
                s_req_txn = s_req_rxn = 0U;
                s_req_pending = false;
                (void)xSemaphoreGive(s_done);
            }
            continue;
        }
        if (changed || (!rs485_is_open() && ((int32_t)(now_ms() - reopen_at) >= 0))) {
            rs485_cfg_t rc = { pc.baud, pc.parity, pc.stop };
            const char *why = rs485_open(&rc);
            lock();
            if (NULL == why) {
                (void)snprintf(s_status, sizeof(s_status), "open %lu %c8%u (real %lu baud)", (unsigned long)pc.baud,
                               pc.parity, (unsigned)pc.stop, (unsigned long)rs485_actual_baud());
            } else {
                (void)snprintf(s_status, sizeof(s_status), "%s", why);
            }
            s_echo = -1;
            unlock();
            reopen_at = now_ms() + REOPEN_MS;
            printf("[MB] %s\r\n", s_status);
        }
        if (!rs485_is_open()) {
            if (s_req_pending) {
                s_res.err = MB_E_PORT;
                s_req_txn = s_req_rxn = 0U;
                s_req_pending = false;
                (void)xSemaphoreGive(s_done);
            }
            continue;
        }

        /* 1. a request from the web page */
        if (s_req_pending) {
            (void)transact(&s_req, &s_res, s_req_tx, &s_req_txn, s_req_rx, &s_req_rxn);
            s_req_pending = false;
            (void)xSemaphoreGive(s_done);
            gap();
            continue;
        }
        /* 2. one step of a bus scan */
        if (s_scan.running) {
            mb_req_t rq;
            memset(&rq, 0, sizeof(rq));
            rq.slave = s_scan.cur;
            rq.fc = s_scan.fc;
            rq.addr = s_scan.addr;
            rq.count = 1U;
            mb_res_t res;
            uint8_t tx[MB_FRAME_MAX], rx[MB_FRAME_MAX];
            size_t txn, rxn;
            int err = transact(&rq, &res, tx, &txn, rx, &rxn);
            lock();
            /* an exception still proves somebody lives at that address */
            if (((0 == err) || (err > 0)) && (s_scan.nfound < SCAN_FOUND_MAX)) {
                s_scan.found[s_scan.nfound].slave = s_scan.cur;
                s_scan.found[s_scan.nfound].err = (int8_t)err;
                s_scan.nfound++;
            }
            if (s_scan.cur >= s_scan.to) {
                s_scan.running = false;
            } else {
                s_scan.cur++;
            }
            unlock();
            gap();
            continue;
        }
        /* 3. the next point that is due */
        uint32_t t = now_ms();
        int due = -1;
        lock();
        for (uint32_t i = 0U; i < s_npt; i++) {
            if ((int32_t)(t - s_pv[i].next_ms) >= 0) {
                s_pv[i].next_ms = t + ((uint32_t)s_pt[i].every_s * 1000U);
                due = (int)i;
                break;
            }
        }
        unlock();
        if (due >= 0) {
            poll_point((uint32_t)due);
            gap();
        }
    } while (false);
    s_reopen_at = reopen_at;
}

static void mb_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10));
        mb_step();
    }
}

bool modbus_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_done = xSemaphoreCreateBinary();
    return (NULL != s_lock) && (NULL != s_done) &&
           (pdPASS == xTaskCreate(mb_task, "modbus", TASK_STACK, NULL, TASK_PRIO, &s_task));
}

/*============================================================================*
 * settings
 *============================================================================*/
const char *modbus_set_port(const char *form, bool save)
{
    char v[16];
    port_t p;
    lock();
    p = s_port;
    unlock();
    if (api_form_get(form, "en", v, sizeof(v))) {
        p.en = (0 == strcmp(v, "1")) || (0 == strcmp(v, "true"));
    }
    if (api_form_get(form, "baud", v, sizeof(v))) {
        long b = strtol(v, NULL, 10);
        if ((b < 1200L) || (b > 115200L)) {
            return "baud 1200..115200";
        }
        p.baud = (uint32_t)b;
    }
    if (api_form_get(form, "parity", v, sizeof(v))) {
        if ((1U != strlen(v)) || (NULL == strchr("NEO", v[0]))) {
            return "parity N, E or O";
        }
        p.parity = v[0];
    }
    if (api_form_get(form, "stop", v, sizeof(v))) {
        if ((0 != strcmp(v, "1")) && (0 != strcmp(v, "2"))) {
            return "stop 1 or 2";
        }
        p.stop = (uint8_t)(v[0] - '0');
    }
    if (api_form_get(form, "tmo", v, sizeof(v))) {
        long t = strtol(v, NULL, 10);
        if ((t < 20L) || (t > 3000L)) {
            return "tmo 20..3000 ms";
        }
        p.tmo = (uint16_t)t;
    }
    if (api_form_get(form, "mqttw", v, sizeof(v))) {
        p.mqttw = (0 == strcmp(v, "1")) || (0 == strcmp(v, "true"));
    }
    lock();
    s_port = p;
    s_port_changed = true;
    unlock();
    if (save) {
        char f[96];
        int n = snprintf(f, sizeof(f), "en=%u&baud=%lu&parity=%c&stop=%u&tmo=%u&mqttw=%u", p.en ? 1U : 0U,
                         (unsigned long)p.baud, p.parity, (unsigned)p.stop, (unsigned)p.tmo, p.mqttw ? 1U : 0U);
        (void)settings_put("modbus", f, (size_t)n);
    }
    return NULL;
}

bool modbus_mqtt_writes_allowed(void)
{
    lock();
    bool w = s_port.en && s_port.mqttw;
    unlock();
    return w;
}

static void utf8_cut(char *s)
{
    size_t n = strlen(s), i = n;
    while ((i > 0U) && (0x80U == ((unsigned char)s[i - 1U] & 0xC0U))) {
        i--;
    }
    if (i > 0U) {
        unsigned char lead = (unsigned char)s[i - 1U];
        size_t need = (lead >= 0xF0U) ? 4U : (lead >= 0xE0U) ? 3U : (lead >= 0xC0U) ? 2U : 1U;
        if ((n - (i - 1U)) < need) {
            s[i - 1U] = '\0';
        }
    }
}

static const char *parse_point(const char *line, point_t *p)
{
    char v[24];
    memset(p, 0, sizeof(*p));
    if (!api_form_get(line, "name", p->name, sizeof(p->name)) || ('\0' == p->name[0])) {
        return "missing name=";
    }
    utf8_cut(p->name);
    if (!api_form_get(line, "slave", v, sizeof(v))) {
        return "missing slave=";
    }
    long x = strtol(v, NULL, 0);
    if ((x < 1L) || (x > 247L)) {
        return "slave 1..247";
    }
    p->slave = (uint8_t)x;
    x = api_form_get(line, "fc", v, sizeof(v)) ? strtol(v, NULL, 0) : 3L;
    if ((x < 1L) || (x > 4L)) {
        return "fc 1, 2, 3 or 4";
    }
    p->fc = (uint8_t)x;
    if (!api_form_get(line, "addr", v, sizeof(v))) {
        return "missing addr=";
    }
    char *end = NULL;
    x = strtol(v, &end, 0);                       /* 0x0101 or 257 */
    if ((end == v) || ('\0' != *end) || (x < 0L) || (x > 65535L)) {
        return "addr 0..65535 (decimal or 0x..)";
    }
    p->addr = (uint16_t)x;
    if (p->fc <= 2U) {
        p->type = MB_T_BIT;
    } else {
        int t = api_form_get(line, "type", v, sizeof(v)) ? mb_type_find(v) : (int)MB_T_U16;
        if ((t < 0) || (MB_T_BIT == (mb_type_t)t)) {
            return "type u16 s16 u32 s32 f32 u32sw s32sw f32sw";
        }
        p->type = (mb_type_t)t;
    }
    p->scale = 1.0f;
    if (api_form_get(line, "scale", v, sizeof(v)) && ('\0' != v[0])) {
        end = NULL;
        p->scale = strtof(v, &end);
        if ((end == v) || ('\0' != *end) || !(p->scale == p->scale)) {
            return "scale must be a number";
        }
    }
    (void)api_form_get(line, "unit", p->unit, sizeof(p->unit));
    utf8_cut(p->unit);
    x = api_form_get(line, "every", v, sizeof(v)) ? strtol(v, NULL, 10) : 2L;
    if ((x < 1L) || (x > 3600L)) {
        return "every 1..3600 s";
    }
    p->every_s = (uint16_t)x;
    return NULL;
}

const char *modbus_set_points(const char *text, bool save)
{
    static char why[64];
    point_t *tmp = calloc(MB_POINTS_MAX, sizeof(point_t));
    if (NULL == tmp) {
        return "out of memory";
    }
    uint32_t n = 0U, line_no = 0U;
    const char *p = (NULL != text) ? text : "";
    char line[200];
    while ('\0' != *p) {
        const char *e = strchr(p, '\n');
        size_t len = (NULL != e) ? (size_t)(e - p) : strlen(p);
        line_no++;
        if (len >= sizeof(line)) {
            free(tmp);
            (void)snprintf(why, sizeof(why), "line %lu too long", (unsigned long)line_no);
            return why;
        }
        memcpy(line, p, len);
        line[len] = '\0';
        if ((len > 0U) && ('\r' == line[len - 1U])) {
            line[--len] = '\0';
        }
        p += len + ((NULL != e) ? 1U : 0U);
        if ((0U == len) || ('#' == line[0])) {
            continue;
        }
        if (n >= MB_POINTS_MAX) {
            free(tmp);
            return "at most 16 points";
        }
        const char *bad = parse_point(line, &tmp[n]);
        if (NULL != bad) {
            free(tmp);
            (void)snprintf(why, sizeof(why), "line %lu: %s", (unsigned long)line_no, bad);
            return why;
        }
        n++;
    }
    lock();
    memcpy(s_pt, tmp, sizeof(point_t) * MB_POINTS_MAX);
    memset(s_pv, 0, sizeof(s_pv));
    uint32_t t = now_ms();
    for (uint32_t i = 0U; i < n; i++) {
        s_pv[i].next_ms = t + (i * 100U);              /* spread the first polls */
    }
    s_npt = n;
    unlock();
    free(tmp);
    if (save) {
        (void)settings_put("mbpts", text, strlen(text));
    }
    return NULL;
}

/*============================================================================*
 * requests from the web page
 *============================================================================*/
const char *modbus_request(const mb_req_t *rq, mb_res_t *res, char *tx_hex, char *rx_hex, size_t hex_cap)
{
    lock();
    bool en = s_port.en;
    uint32_t tmo = s_port.tmo;
    unlock();
    if (!en) {
        return "Modbus is off: enable it first";
    }
    if (s_req_pending) {
        return "busy";
    }
    (void)xSemaphoreTake(s_done, 0);
    s_req = *rq;
    s_req_pending = true;
    if (pdTRUE != xSemaphoreTake(s_done, pdMS_TO_TICKS(tmo + 1500U))) {
        return "the Modbus task did not answer";
    }
    *res = s_res;
    if (NULL != tx_hex) {
        hex(tx_hex, hex_cap, s_req_tx, s_req_txn);
    }
    if (NULL != rx_hex) {
        hex(rx_hex, hex_cap, s_req_rx, s_req_rxn);
    }
    return NULL;
}

const char *modbus_scan(uint8_t from, uint8_t to, uint8_t fc, uint16_t addr)
{
    if ((from < 1U) || (to > 247U) || (from > to) || (fc < 1U) || (fc > 4U)) {
        return "from/to 1..247, fc 1..4";
    }
    lock();
    bool en = s_port.en;
    if (en) {
        s_scan.running = true;
        s_scan.from = from;
        s_scan.to = to;
        s_scan.cur = from;
        s_scan.fc = fc;
        s_scan.addr = addr;
        s_scan.nfound = 0U;
    }
    unlock();
    return en ? NULL : "Modbus is off: enable it first";
}

/*============================================================================*
 * reading out
 *============================================================================*/
static bool fresh(uint32_t i, uint32_t t)
{
    const pval_t *v = &s_pv[i];
    uint32_t max_age = (3U * (uint32_t)s_pt[i].every_s * 1000U) + 5000U;
    return v->ever && ((t - v->t_ms) <= max_age);
}

uint32_t modbus_point_count(void)
{
    return s_npt;
}

const char *modbus_point_name(uint32_t i)
{
    return (i < s_npt) ? s_pt[i].name : "";
}

bool modbus_point_value(uint32_t i, float *out)
{
    bool ok = false;
    lock();
    if ((i < s_npt) && s_port.en && fresh(i, now_ms())) {
        *out = (float)s_pv[i].v;
        ok = true;
    }
    unlock();
    return ok;
}

size_t modbus_points_text(char *out, size_t cap)
{
    out_t o = { out, cap, 0U };
    out[0] = '\0';
    lock();
    for (uint32_t i = 0U; i < s_npt; i++) {
        const point_t *p = &s_pt[i];
        char sc[24];
        modbus_fmt_num(sc, sizeof(sc), (double)p->scale);
        size_t n = 0U;
        char line[200];
        n = api_form_add(line, sizeof(line), n, "name", p->name);
        char v[16];
        (void)snprintf(v, sizeof(v), "%u", (unsigned)p->slave);
        n = api_form_add(line, sizeof(line), n, "slave", v);
        (void)snprintf(v, sizeof(v), "%u", (unsigned)p->fc);
        n = api_form_add(line, sizeof(line), n, "fc", v);
        (void)snprintf(v, sizeof(v), "%u", (unsigned)p->addr);
        n = api_form_add(line, sizeof(line), n, "addr", v);
        n = api_form_add(line, sizeof(line), n, "type", mb_type_name(p->type));
        n = api_form_add(line, sizeof(line), n, "scale", sc);
        n = api_form_add(line, sizeof(line), n, "unit", p->unit);
        (void)snprintf(v, sizeof(v), "%u", (unsigned)p->every_s);
        (void)api_form_add(line, sizeof(line), n, "every", v);
        put(&o, "%s\n", line);
    }
    unlock();
    return o.n;
}

size_t modbus_values_json(char *out, size_t cap)
{
    out_t o = { out, cap, 0U };
    uint32_t t = now_ms();
    put(&o, "{");
    lock();
    for (uint32_t i = 0U; i < s_npt; i++) {
        put(&o, (0U == i) ? "" : ",");
        put_str(&o, s_pt[i].name);
        put(&o, ":");
        if (s_port.en && fresh(i, t)) {
            put_num(&o, s_pv[i].v);
        } else {
            put(&o, "null");
        }
    }
    unlock();
    put(&o, "}");
    return o.n;
}

size_t modbus_json(char *out, size_t cap)
{
    out_t o = { out, cap, 0U };
    uint32_t t = now_ms();
    lock();
    put(&o, "{\"en\":%s,\"open\":%s,\"baud\":%lu,\"actual\":%lu,\"parity\":\"%c\",\"stop\":%u,\"tmo\":%u,\"mqttw\":%s,",
        s_port.en ? "true" : "false", rs485_is_open() ? "true" : "false", (unsigned long)s_port.baud,
        (unsigned long)rs485_actual_baud(), s_port.parity, (unsigned)s_port.stop, (unsigned)s_port.tmo,
        s_port.mqttw ? "true" : "false");
    put(&o, "\"status\":");
    put_str(&o, s_status);
    put(&o, ",\"echo\":%s,", (s_echo < 0) ? "null" : (s_echo ? "true" : "false"));
    put(&o, "\"stats\":{\"tx\":%lu,\"ok\":%lu,\"timeout\":%lu,\"crc\":%lu,\"exception\":%lu,\"other\":%lu},",
        (unsigned long)s_st.tx, (unsigned long)s_st.ok, (unsigned long)s_st.timeout, (unsigned long)s_st.crc,
        (unsigned long)s_st.exc, (unsigned long)s_st.other);
    put(&o, "\"points\":[");
    for (uint32_t i = 0U; i < s_npt; i++) {
        const point_t *p = &s_pt[i];
        const pval_t *v = &s_pv[i];
        put(&o, "%s{\"name\":", (0U == i) ? "" : ",");
        put_str(&o, p->name);
        put(&o, ",\"slave\":%u,\"fc\":%u,\"addr\":%u,\"type\":\"%s\",\"scale\":", (unsigned)p->slave,
            (unsigned)p->fc, (unsigned)p->addr, mb_type_name(p->type));
        put_num(&o, (double)p->scale);
        put(&o, ",\"unit\":");
        put_str(&o, p->unit);
        put(&o, ",\"every\":%u,\"value\":", (unsigned)p->every_s);
        if (s_port.en && fresh(i, t)) {
            put_num(&o, v->v);
        } else {
            put(&o, "null");
        }
        put(&o, ",\"ok\":%s,\"error\":", v->ok ? "true" : "false");
        put_str(&o, (0 == v->err) ? "" : mb_err_text(v->err));
        put(&o, ",\"age_s\":");
        if (v->ever) {
            put(&o, "%lu", (unsigned long)((t - v->t_ms) / 1000U));
        } else {
            put(&o, "null");
        }
        put(&o, ",\"polls\":%lu,\"fails\":%lu}", (unsigned long)v->polls, (unsigned long)v->fails);
    }
    put(&o, "],\"scan\":{\"running\":%s,\"from\":%u,\"to\":%u,\"at\":%u,\"found\":[", s_scan.running ? "true" : "false",
        (unsigned)s_scan.from, (unsigned)s_scan.to, (unsigned)s_scan.cur);
    for (uint32_t i = 0U; i < s_scan.nfound; i++) {
        put(&o, "%s{\"slave\":%u,\"answer\":", (0U == i) ? "" : ",", (unsigned)s_scan.found[i].slave);
        put_str(&o, mb_err_text(s_scan.found[i].err));
        put(&o, "}");
    }
    put(&o, "]},\"log\":[");
    uint32_t first = (s_log_n > LOG_LEN) ? (s_log_n - LOG_LEN) : 0U;
    for (uint32_t k = first; k < s_log_n; k++) {
        const logent_t *e = &s_log[k % LOG_LEN];
        char h[LOG_BYTES * 3U + 4U];
        hex(h, sizeof(h), e->b, e->shown);
        put(&o, "%s{\"ago_ms\":%lu,\"dir\":\"%c\",\"n\":%u,\"hex\":\"%s%s\"}", (k == first) ? "" : ",",
            (unsigned long)(t - e->t_ms), e->dir, (unsigned)e->n, h, (e->n > e->shown) ? " ..." : "");
    }
    put(&o, "]}");
    unlock();
    return o.n;
}

/*============================================================================*
 * the web page's request tool (also /api/modbus/write)
 *============================================================================*/
size_t modbus_request_json(const char *form, bool write_only, char *out, size_t cap, int *code)
{
    out_t o = { out, cap, 0U };
    char v[200];
    mb_req_t rq;
    memset(&rq, 0, sizeof(rq));
    const char *why = NULL;
    long x;
    x = api_form_get(form, "slave", v, sizeof(v)) ? strtol(v, NULL, 0) : -1L;
    if ((x < 0L) || (x > 247L)) {
        why = "slave 0..247 (0 = broadcast write)";
    }
    rq.slave = (uint8_t)x;
    x = api_form_get(form, "fc", v, sizeof(v)) ? strtol(v, NULL, 0) : (write_only ? 6L : 3L);
    rq.fc = (uint8_t)x;
    if ((NULL == why) && (x != 1L) && (x != 2L) && (x != 3L) && (x != 4L) && (x != 5L) && (x != 6L) && (x != 16L)) {
        why = "fc 1 2 3 4 5 6 16";
    }
    if ((NULL == why) && write_only && (5U != rq.fc) && (6U != rq.fc) && (16U != rq.fc)) {
        why = "writes only: fc 5, 6 or 16";
    }
    char *end = NULL;
    x = api_form_get(form, "addr", v, sizeof(v)) ? strtol(v, &end, 0) : -1L;
    if ((NULL == why) && ((x < 0L) || (x > 65535L))) {
        why = "addr 0..65535 (decimal or 0x..)";
    }
    rq.addr = (uint16_t)x;
    if ((NULL == why) && ((5U == rq.fc) || (6U == rq.fc))) {
        x = api_form_get(form, "value", v, sizeof(v)) ? strtol(v, NULL, 0) : -1L;
        if ((x < -32768L) || (x > 65535L)) {
            why = "value -32768..65535";
        }
        rq.values[0] = (uint16_t)x;
        rq.count = 1U;
    } else if ((NULL == why) && (16U == rq.fc)) {
        if (!api_form_get(form, "values", v, sizeof(v))) {
            why = "values=1,2,3";
        }
        const char *p = v;
        while ((NULL == why) && ('\0' != *p)) {
            x = strtol(p, &end, 0);
            if ((end == p) || (rq.count >= MB_MAX_REGS) || (x < -32768L) || (x > 65535L)) {
                why = "values: up to 32 numbers -32768..65535, comma separated";
                break;
            }
            rq.values[rq.count++] = (uint16_t)x;
            p = end;
            while ((',' == *p) || (' ' == *p)) {
                p++;
            }
        }
        if ((NULL == why) && (0U == rq.count)) {
            why = "values=1,2,3";
        }
    } else if (NULL == why) {
        x = api_form_get(form, "count", v, sizeof(v)) ? strtol(v, NULL, 0) : 1L;
        long mx = (rq.fc <= 2U) ? (long)(MB_MAX_REGS * 2U) : (long)MB_MAX_REGS;
        if ((x < 1L) || (x > mx)) {
            why = (rq.fc <= 2U) ? "count 1..64" : "count 1..32";
        }
        rq.count = (uint16_t)x;
        if ((NULL == why) && (0U == rq.slave)) {
            why = "a read needs slave 1..247";
        }
    }
    if (NULL != why) {
        *code = 400;
        put(&o, "{\"ok\":false,\"error\":");
        put_str(&o, why);
        put(&o, "}");
        return o.n;
    }
    mb_res_t res;
    char tx[MB_FRAME_MAX * 3U], rx[MB_FRAME_MAX * 3U];
    why = modbus_request(&rq, &res, tx, rx, sizeof(tx));
    if (NULL != why) {
        *code = 503;
        put(&o, "{\"ok\":false,\"error\":");
        put_str(&o, why);
        put(&o, "}");
        return o.n;
    }
    *code = 200;
    put(&o, "{\"ok\":%s,\"error\":", (0 == res.err) ? "true" : "false");
    put_str(&o, (0 == res.err) ? "" : mb_err_text(res.err));
    put(&o, ",\"tx\":\"%s\",\"rx\":\"%s\",\"values\":[", tx, rx);
    for (uint32_t i = 0U; i < res.n; i++) {
        put(&o, "%s%u", (0U == i) ? "" : ",", (unsigned)res.regs[i]);
    }
    put(&o, "]}");
    return o.n;
}
