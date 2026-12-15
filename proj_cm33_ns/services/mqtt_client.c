/*******************************************************************************
 * mqtt_client.c — MQTT client (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Built on the Infineon MQTT library (coreMQTT + secure-sockets + mbedTLS),
 * the same stack the TESAIoT SDK runs on this board. Works with any MQTT
 * 3.1.1 broker: test.mosquitto.org, broker.hivemq.com, broker.emqx.io,
 * HiveMQ Cloud, or your own EMQX / Mosquitto.
 *
 * One task owns the connection:
 *   - waits for the router link, connects (plain / TLS), last will "offline"
 *   - publishes status, info, Home Assistant discovery, then telemetry every
 *     N seconds and vision results while the camera runs
 *   - runs commands from <base>/cmd/... through the same API as the web page
 *   - reconnects with back-off (5 s .. 60 s) and applies new settings by
 *     reconnecting
 * The library's event thread only copies incoming messages into a queue.
 ******************************************************************************/
#include "mqtt_client.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "cy_mqtt_api.h"

#include "ai_link.h"
#include "api.h"
#include "app_config.h"
#include "app_shared.h"
#include "mqtt_ca_bundle.h"
#include "net_manager.h"
#include "time_sync.h"

#define MQTT_TASK_STACK       (1536U)     /* words: TLS handshake runs here  */
#define MQTT_TASK_PRIO        (tskIDLE_PRIORITY + 2U)
#define NETBUF_SIZE           (4096U)     /* largest MQTT packet in or out   */
#define PUB_MAX               (4096U)
#define TOPIC_MAX             (128U)
#define RX_PAYLOAD_MAX        (512U)
#define RX_QUEUE_LEN          (4U)
#define LOOP_MS               (250U)
#define KEEPALIVE_S           (60U)
#define BACKOFF_MIN_MS        (5000U)
#define BACKOFF_MAX_MS        (60000U)
#define VISION_MIN_GAP_MS     (1000U)

typedef struct {
    char     topic[TOPIC_MAX];
    char     payload[RX_PAYLOAD_MAX];
    uint16_t len;
    bool     truncated;
} rx_msg_t;

/* configuration: written by any task under s_lock, applied by the MQTT task */
static SemaphoreHandle_t s_lock;
static mqtt_cfg_t        s_cfg;
static volatile bool     s_dirty;
static char             *s_ca_pending;        /* malloc'ed PEM or NULL */
static size_t            s_ca_pending_len;

/* owned by the MQTT task */
static mqtt_cfg_t        s_act;               /* settings of the live session */
static char             *s_ca_active;         /* copy used by the live session */
static bool              s_lib_ready;
static cy_mqtt_t         s_handle;
static bool              s_connected;
static uint8_t           s_netbuf[NETBUF_SIZE];
static char              s_pub[PUB_MAX];
static char              s_form[RX_PAYLOAD_MAX + 8U];
static char              s_client_id[48];
static char              s_base[64];
static char              s_node[48];          /* client id usable in HA topics */
static char              s_t_status[96];
static char              s_t_cmd[96];
static char              s_will_payload[8] = "offline";
static char              s_descriptor[8] = "cuee";
static cy_awsport_ssl_credentials_t s_cred;
static cy_mqtt_broker_info_t        s_broker;
static cy_mqtt_publish_info_t       s_will;
static shm_mqtt_t        s_st;                /* status published to shm.mqtt */
static rx_msg_t          s_rx;

typedef struct {
    char rule[24];
    char text[128];
} ev_msg_t;

/* shared with the library's event thread / the rules task */
static QueueHandle_t     s_rxq;
static QueueHandle_t     s_evq;
static volatile bool     s_lost;
static volatile uint32_t s_rx_count;

/*============================================================================*
 * status block
 *============================================================================*/
static void status_publish(void)
{
    s_st.rx_msgs = s_rx_count;
    shm_publish(&app_shm()->mqtt, &s_st, sizeof(s_st));
}

static void set_state(uint8_t st, const char *err)
{
    s_st.state = st;
    if (NULL != err) {
        (void)snprintf(s_st.last_error, sizeof(s_st.last_error), "%s", err);
    }
    status_publish();
}

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/*============================================================================*
 * configuration (any task)
 *============================================================================*/
static void copy_str(char *dst, size_t cap, const char *src)
{
    (void)snprintf(dst, cap, "%s", (NULL != src) ? src : "");
}

static bool topic_ok(const char *t)
{
    for (; '\0' != *t; t++) {
        if (('+' == *t) || ('#' == *t) || ((unsigned char)*t < 0x20U)) {
            return false;
        }
    }
    return true;
}

void mqtt_get_config(mqtt_cfg_t *out)
{
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_cfg;
    (void)xSemaphoreGive(s_lock);
}

const char *mqtt_set_config(const mqtt_cfg_t *in)
{
    mqtt_cfg_t c = *in;
    c.host[sizeof(c.host) - 1U] = '\0';
    c.user[sizeof(c.user) - 1U] = '\0';
    c.pass[sizeof(c.pass) - 1U] = '\0';
    c.client_id[sizeof(c.client_id) - 1U] = '\0';
    c.base[sizeof(c.base) - 1U] = '\0';
    /* trim a trailing '/' from the topic prefix */
    size_t bl = strlen(c.base);
    while ((bl > 0U) && ('/' == c.base[bl - 1U])) {
        c.base[--bl] = '\0';
    }
    if (c.enabled && ('\0' == c.host[0])) {
        return "broker host required";
    }
    if (NULL != strchr(c.host, ' ')) {
        return "host must not contain spaces";
    }
    if (0U == c.port) {
        c.port = (MQTT_TLS_OFF == c.tls) ? 1883U : 8883U;
    }
    if (c.tls > MQTT_TLS_NO_VERIFY) {
        return "tls must be 0, 1 or 2";
    }
    if ((c.interval_s < 1U) || (c.interval_s > 3600U)) {
        return "interval 1..3600 s";
    }
    if (!topic_ok(c.base) || !topic_ok(c.client_id)) {
        return "topic / client id must not contain + # or control characters";
    }
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = c;
    s_dirty = true;
    (void)xSemaphoreGive(s_lock);
    printf("[MQTT] settings: %s %s:%u tls=%u\r\n", c.enabled ? "on" : "off", c.host,
           (unsigned)c.port, (unsigned)c.tls);
    return NULL;
}

void mqtt_request_enable(bool on)
{
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!on || ('\0' != s_cfg.host[0])) {
        s_cfg.enabled = on;
        s_dirty = true;
    }
    (void)xSemaphoreGive(s_lock);
}

const char *mqtt_set_custom_ca(const char *pem, size_t len)
{
    char *copy = NULL;
    if ((NULL != pem) && (len > 0U)) {
        if (len > MQTT_CUSTOM_CA_MAX) {
            return "certificate too large (max 4 KB)";
        }
        if (NULL == strstr(pem, "-----BEGIN CERTIFICATE-----")) {
            return "not a PEM certificate (-----BEGIN CERTIFICATE-----)";
        }
        copy = malloc(len + 1U);
        if (NULL == copy) {
            return "out of memory";
        }
        memcpy(copy, pem, len);
        copy[len] = '\0';
    }
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    free(s_ca_pending);
    s_ca_pending = copy;
    s_ca_pending_len = (NULL != copy) ? len : 0U;
    s_dirty = true;                       /* reconnect so the new CA is used */
    (void)xSemaphoreGive(s_lock);
    return NULL;
}

bool mqtt_has_custom_ca(void)
{
    return NULL != s_ca_pending;
}

/*============================================================================*
 * library event thread: copy and leave
 *============================================================================*/
static void on_event(cy_mqtt_t handle, cy_mqtt_event_t event, void *user)
{
    (void)handle;
    (void)user;
    if (CY_MQTT_EVENT_TYPE_DISCONNECT == event.type) {
        s_lost = true;
        return;
    }
    if (CY_MQTT_EVENT_TYPE_SUBSCRIPTION_MESSAGE_RECEIVE != event.type) {
        return;
    }
    static rx_msg_t m;                    /* only this thread writes it */
    const cy_mqtt_received_msg_info_t *r = &event.data.pub_msg.received_message;
    size_t tl = r->topic_len;
    if ((NULL == r->topic) || (tl >= sizeof(m.topic))) {
        return;
    }
    memcpy(m.topic, r->topic, tl);
    m.topic[tl] = '\0';
    size_t pl = r->payload_len;
    m.truncated = (pl >= sizeof(m.payload));
    if (m.truncated) {
        pl = sizeof(m.payload) - 1U;
    }
    if ((NULL != r->payload) && (pl > 0U)) {
        memcpy(m.payload, r->payload, pl);
    }
    m.payload[pl] = '\0';
    m.len = (uint16_t)pl;
    s_rx_count++;
    (void)xQueueSend(s_rxq, &m, 0);       /* drop if the task is behind */
}

/*============================================================================*
 * publishing
 *============================================================================*/
static bool pub(const char *topic, const char *payload, size_t len, cy_mqtt_qos_t qos, bool retain)
{
    if (!s_connected) {
        return false;
    }
    cy_mqtt_publish_info_t p;
    memset(&p, 0, sizeof(p));
    p.qos = qos;
    p.retain = retain;
    p.topic = topic;
    p.topic_len = (uint16_t)strlen(topic);
    p.payload = payload;
    p.payload_len = len;
    cy_rslt_t r = cy_mqtt_publish(s_handle, &p);
    if (CY_RSLT_SUCCESS != r) {
        printf("[MQTT] publish %s failed 0x%08lx\r\n", topic, (unsigned long)r);
        s_lost = true;                    /* let the loop reconnect */
        return false;
    }
    s_st.tx_msgs++;
    return true;
}

static bool pub_str(const char *topic, const char *payload, bool retain)
{
    return pub(topic, payload, strlen(payload), retain ? CY_MQTT_QOS1 : CY_MQTT_QOS0, retain);
}

static void pub_sub(const char *sub, const char *payload, size_t len, bool retain)
{
    char t[TOPIC_MAX];
    (void)snprintf(t, sizeof(t), "%s/%s", s_base, sub);
    (void)pub(t, payload, len, retain ? CY_MQTT_QOS1 : CY_MQTT_QOS0, retain);
}

static void publish_info(void)
{
    shm_net_t n;
    (void)shm_read(&app_shm()->net, &n, sizeof(n));
    n.sta_ip[sizeof(n.sta_ip) - 1U] = '\0';
    n.mac[sizeof(n.mac) - 1U] = '\0';
    int len = snprintf(s_pub, sizeof(s_pub),
                       "{\"name\":\"%s\",\"version\":\"%s\",\"board\":\"TESAIoT Dev Kit (KIT_PSE84_AI)\","
                       "\"client_id\":\"%s\",\"ip\":\"%s\",\"mac\":\"%s\",\"dashboard\":\"http://%s/\","
                       "\"telemetry_s\":%u,\"commands\":%s}",
                       APP_FW_NAME, APP_FW_VERSION, s_client_id, n.sta_ip, n.mac, n.sta_ip,
                       (unsigned)s_act.interval_s, s_act.remote_cmd ? "true" : "false");
    if (len > 0) {
        pub_sub("info", s_pub, (size_t)len, true);
    }
}

static void publish_telemetry(void)
{
    size_t len = api_telemetry(s_pub, sizeof(s_pub));
    pub_sub("telemetry", s_pub, len, false);
}

static void json_esc(char *out, size_t cap, const char *in)
{
    size_t o = 0U;
    for (; ('\0' != *in) && ((o + 7U) < cap); in++) {
        unsigned char c = (unsigned char)*in;
        if (('"' == c) || ('\\' == c)) {
            out[o++] = '\\';
            out[o++] = (char)c;
        } else if (c < 0x20U) {
            o += (size_t)snprintf(&out[o], cap - o, "\\u%04x", c);
        } else {
            out[o++] = (char)c;
        }
    }
    out[o] = '\0';
}

bool mqtt_event(const char *rule, const char *text)
{
    ev_msg_t m;
    (void)snprintf(m.rule, sizeof(m.rule), "%s", (NULL != rule) ? rule : "");
    (void)snprintf(m.text, sizeof(m.text), "%s", (NULL != text) ? text : "");
    return (NULL != s_evq) && (pdTRUE == xQueueSend(s_evq, &m, 0));
}

static void publish_events(void)
{
    ev_msg_t m;
    while (pdTRUE == xQueueReceive(s_evq, &m, 0)) {
        char r[56];
        char t[260];
        char iso[32];
        json_esc(r, sizeof(r), m.rule);
        json_esc(t, sizeof(t), m.text);
        if (!time_sync_iso_local(iso, sizeof(iso))) {
            iso[0] = '\0';
        }
        int len = snprintf(s_pub, sizeof(s_pub), "{\"rule\":\"%s\",\"text\":\"%s\",\"time\":\"%s\",\"ts\":%lu}",
                           r, t, iso, (unsigned long)time_sync_epoch());
        if (len > 0) {
            pub_sub("event", s_pub, (size_t)len, false);
        }
    }
}

/* <base>/ai when an on-board AI result changes: {"source","label","score","time"} */
static void publish_ai(bool force)
{
    static char last[AI_SOURCES][24];
    shm_ai_t a;
    if (!ai_link_state(&a)) {
        return;
    }
    for (uint32_t i = 0U; i < AI_SOURCES; i++) {
        const shm_ai_src_t *s = &a.src[i];
        char lab[24] = "";
        if ((0U != s->loaded) && (0U != s->runs)) {
            (void)snprintf(lab, sizeof(lab), "%.23s", (s->top >= 0) ? s->labels[(uint8_t)s->top & 7U] : "?");
        }
        if (!force && (0 == strcmp(lab, last[i]))) {
            continue;
        }
        memcpy(last[i], lab, sizeof(lab));
        if ('\0' == lab[0]) {
            continue;
        }
        char esc[64], iso[32];
        json_esc(esc, sizeof(esc), lab);
        if (!time_sync_iso_local(iso, sizeof(iso))) {
            iso[0] = '\0';
        }
        int len = snprintf(s_pub, sizeof(s_pub), "{\"source\":\"%s\",\"label\":\"%s\",\"score\":%u,\"time\":\"%s\"}",
                           ai_link_src_name(i), esc, (unsigned)s->score, iso);
        if (len > 0) {
            pub_sub("ai", s_pub, (size_t)len, false);
        }
    }
}

static void publish_vision(void)
{
    size_t len = 0U;
    (void)api_call(API_FROM_MQTT, false, "/api/vision", NULL, NULL, s_pub, sizeof(s_pub), &len);
    pub_sub("vision", s_pub, len, false);
}

/*============================================================================*
 * Home Assistant discovery (homeassistant/<component>/<node>/<key>/config)
 *============================================================================*/
typedef struct {
    const char *comp;       /* sensor, binary_sensor, switch, button, select */
    const char *key;
    const char *name;
    const char *unit;       /* NULL: none */
    const char *dev_class;  /* NULL: none */
    const char *tpl;        /* value template; NULL = {{ value_json.<key> }} */
    const char *extra;      /* extra JSON members (already escaped), or NULL */
} ha_ent_t;

#define RGB_OPTS "['Manual','Pots','Compass','Radar','Sound']"

static const ha_ent_t k_ha[] = {
    { "sensor", "temp_c",       "Temperature",  "\\u00b0C", "temperature", NULL, "\"stat_cla\":\"measurement\"" },
    { "sensor", "humidity_pct", "Humidity",     "%",        "humidity",    NULL, "\"stat_cla\":\"measurement\"" },
    { "sensor", "pressure_hpa", "Pressure",     "hPa",      "atmospheric_pressure", NULL, "\"stat_cla\":\"measurement\"" },
    { "sensor", "heading_deg",  "Heading",      "\\u00b0",  NULL, NULL, NULL },
    { "sensor", "sound_dbfs",   "Sound level",  "dBFS",     NULL, NULL, "\"stat_cla\":\"measurement\"" },
    { "sensor", "radar_motion", "Radar motion", NULL,       NULL, NULL, NULL },
    { "sensor", "pot1",         "Knob VR1",     "%",        NULL, "{{ value_json.pots_pct[0] }}", NULL },
    { "sensor", "pot2",         "Knob VR2",     "%",        NULL, "{{ value_json.pots_pct[1] }}", NULL },
    { "sensor", "pot3",         "Knob VR3",     "%",        NULL, "{{ value_json.pots_pct[2] }}", NULL },
    { "sensor", "pot4",         "Knob VR4",     "%",        NULL, "{{ value_json.pots_pct[3] }}", NULL },
    { "sensor", "vision_top",   "Vision",       NULL,       NULL, NULL, NULL },
    { "sensor", "ai_motion",    "AI motion",    NULL,       NULL, NULL, NULL },
    { "sensor", "ai_sound",     "AI sound",     NULL,       NULL, NULL, NULL },
    { "sensor", "ai_radar",     "AI radar",     NULL,       NULL, NULL, NULL },
    { "sensor", "rssi_dbm",     "Wi-Fi signal", "dBm",      "signal_strength", NULL, "\"ent_cat\":\"diagnostic\"" },
    { "binary_sensor", "radar_presence", "Presence", NULL, "occupancy",
      "{{ 'ON' if value_json.radar_presence else 'OFF' }}", NULL },
    { "switch", "led0", "LED 1", NULL, NULL, "{{ 'ON' if value_json.led[0] else 'OFF' }}", NULL },
    { "switch", "led1", "LED 2", NULL, NULL, "{{ 'ON' if value_json.led[1] else 'OFF' }}", NULL },
    { "button", "compass_reset", "Compass calibrate", NULL, NULL, NULL, NULL },
    { "select", "rgb_mode", "RGB matrix", NULL, NULL,
      "{{ " RGB_OPTS "[value_json.rgb_mode|int(0)] }}",
      "\"options\":[\"Manual\",\"Pots\",\"Compass\",\"Radar\",\"Sound\"],"
      "\"cmd_tpl\":\"mode={{ " RGB_OPTS ".index(value) }}\"" },
};

static void ha_announce(bool remove)
{
    shm_net_t n;
    (void)shm_read(&app_shm()->net, &n, sizeof(n));
    n.sta_ip[sizeof(n.sta_ip) - 1U] = '\0';
    for (uint32_t i = 0U; i < (sizeof(k_ha) / sizeof(k_ha[0])); i++) {
        const ha_ent_t *e = &k_ha[i];
        char topic[TOPIC_MAX];
        (void)snprintf(topic, sizeof(topic), "homeassistant/%s/%s/%s/config", e->comp, s_node, e->key);
        if (remove) {
            (void)pub(topic, "", 0U, CY_MQTT_QOS1, true);   /* empty retained = delete */
            continue;
        }
        int len = snprintf(s_pub, sizeof(s_pub),
                           "{\"name\":\"%s\",\"uniq_id\":\"%s_%s\",\"avty_t\":\"%s\",",
                           e->name, s_node, e->key, s_t_status);
        if (0 == strcmp(e->comp, "button")) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                            "\"cmd_t\":\"%s/cmd/compass/reset\",", s_base);
        } else {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                            "\"stat_t\":\"%s/telemetry\",", s_base);
            if (NULL != e->tpl) {
                len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len, "\"val_tpl\":\"%s\",", e->tpl);
            } else {
                len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                                "\"val_tpl\":\"{{ value_json.%s }}\",", e->key);
            }
        }
        if (0 == strcmp(e->comp, "switch")) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                            "\"cmd_t\":\"%s/cmd/%s\",", s_base, e->key);
        } else if (0 == strcmp(e->comp, "select")) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                            "\"cmd_t\":\"%s/cmd/rgb\",", s_base);
        }
        if (NULL != e->unit) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len, "\"unit_of_meas\":\"%s\",", e->unit);
        }
        if (NULL != e->dev_class) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len, "\"dev_cla\":\"%s\",", e->dev_class);
        }
        if (NULL != e->extra) {
            len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len, "%s,", e->extra);
        }
        len += snprintf(&s_pub[len], sizeof(s_pub) - (size_t)len,
                        "\"dev\":{\"ids\":[\"%s\"],\"name\":\"CUEE E84 %s\",\"mf\":\"NKR ESID CUEE\","
                        "\"mdl\":\"PSoC Edge E84 AI kit (TESAIoT)\",\"sw\":\"%s\",\"cu\":\"http://%s/\"}}",
                        s_node, &s_client_id[(strlen(s_client_id) > 6U) ? strlen(s_client_id) - 6U : 0U],
                        APP_FW_VERSION, n.sta_ip);
        if ((len > 0) && ((size_t)len < sizeof(s_pub))) {
            (void)pub(topic, s_pub, (size_t)len, CY_MQTT_QOS1, true);
        }
    }
    printf("[MQTT] Home Assistant discovery %s (%u entities)\r\n", remove ? "removed" : "sent",
           (unsigned)(sizeof(k_ha) / sizeof(k_ha[0])));
}

/*============================================================================*
 * commands: <base>/cmd/<api path> -> api_call(), answer on <base>/reply/...
 *============================================================================*/
static bool word_is(const char *s, const char *w)
{
    while ((' ' == *s) || ('"' == *s)) {
        s++;
    }
    size_t n = strlen(w);
    for (size_t i = 0U; i < n; i++) {
        if (tolower((unsigned char)s[i]) != w[i]) {
            return false;
        }
    }
    const char *e = &s[n];
    while ((' ' == *e) || ('"' == *e) || ('\r' == *e) || ('\n' == *e)) {
        e++;
    }
    return '\0' == *e;
}

static void reply_error(const char *topic, const char *msg)
{
    int len = snprintf(s_pub, sizeof(s_pub), "{\"ok\":false,\"error\":\"%s\"}", msg);
    if (len > 0) {
        (void)pub(topic, s_pub, (size_t)len, CY_MQTT_QOS0, false);
    }
}

static void handle_command(const rx_msg_t *m)
{
    size_t bl = strlen(s_t_cmd) - 1U;               /* s_t_cmd = "<base>/cmd/#" */
    if ((strlen(m->topic) <= bl) || (0 != strncmp(m->topic, s_t_cmd, bl))) {
        return;
    }
    const char *name = &m->topic[bl];               /* "led", "compass/reset", ... */
    char path[64];
    char reply_t[TOPIC_MAX];
    (void)snprintf(reply_t, sizeof(reply_t), "%s/reply/%s", s_base, name);
    size_t len = 0U;
    int code;

    if (m->truncated) {
        reply_error(reply_t, "payload too long");
        return;
    }
    /* Home Assistant switches: <base>/cmd/led0 with ON / OFF / TOGGLE */
    if (((0 == strcmp(name, "led0")) || (0 == strcmp(name, "led1")))) {
        const char *act = word_is(m->payload, "on") || word_is(m->payload, "1") ||
                          word_is(m->payload, "true") ? "on=1" :
                          word_is(m->payload, "off") || word_is(m->payload, "0") ||
                          word_is(m->payload, "false") ? "on=0" :
                          word_is(m->payload, "toggle") ? "toggle=1" : NULL;
        if (NULL == act) {
            reply_error(reply_t, "payload ON, OFF or TOGGLE");
            return;
        }
        (void)snprintf(s_form, sizeof(s_form), "i=%c&%s", name[3], act);
        code = api_call(API_FROM_MQTT, true, "/api/led", NULL, s_form, s_pub, sizeof(s_pub), &len);
    } else {
        if ((strlen(name) + 6U) >= sizeof(path)) {
            return;
        }
        (void)snprintf(path, sizeof(path), "/api/%s", name);
        if (!api_json_to_form(m->payload, s_form, sizeof(s_form))) {
            reply_error(reply_t, "payload: a=1&b=2 or a flat JSON object");
            return;
        }
        /* An empty payload reads (GET), anything else changes (POST). */
        code = api_call(API_FROM_MQTT, '\0' != s_form[0], path, NULL, s_form, s_pub, sizeof(s_pub), &len);
    }
    printf("[MQTT] cmd %s -> %d\r\n", name, code);
    (void)pub(reply_t, s_pub, len, CY_MQTT_QOS0, false);
}

/*============================================================================*
 * session
 *============================================================================*/
static bool is_ip_literal(const char *h)
{
    for (; '\0' != *h; h++) {
        if (!(isdigit((unsigned char)*h) || ('.' == *h))) {
            return false;
        }
    }
    return true;
}

static void derive_identity(void)
{
    shm_net_t n;
    (void)shm_read(&app_shm()->net, &n, sizeof(n));
    /* "AA:BB:CC:DD:EE:FF" -> "ddeeff" */
    char hex6[7] = "000000";
    size_t ml = strnlen(n.mac, sizeof(n.mac));
    if (ml >= 17U) {
        const char *p = &n.mac[9];
        hex6[0] = (char)tolower((unsigned char)p[0]);
        hex6[1] = (char)tolower((unsigned char)p[1]);
        hex6[2] = (char)tolower((unsigned char)p[3]);
        hex6[3] = (char)tolower((unsigned char)p[4]);
        hex6[4] = (char)tolower((unsigned char)p[6]);
        hex6[5] = (char)tolower((unsigned char)p[7]);
    }
    if ('\0' != s_act.client_id[0]) {
        copy_str(s_client_id, sizeof(s_client_id), s_act.client_id);
    } else {
        (void)snprintf(s_client_id, sizeof(s_client_id), "cuee-e84-%s", hex6);
    }
    if ('\0' != s_act.base[0]) {
        copy_str(s_base, sizeof(s_base), s_act.base);
    } else {
        (void)snprintf(s_base, sizeof(s_base), "cuee/e84-%s", hex6);
    }
    size_t i = 0U;
    for (; ('\0' != s_client_id[i]) && (i < (sizeof(s_node) - 1U)); i++) {
        char c = s_client_id[i];
        s_node[i] = (isalnum((unsigned char)c) || ('_' == c) || ('-' == c)) ? c : '_';
    }
    s_node[i] = '\0';
    (void)snprintf(s_t_status, sizeof(s_t_status), "%s/status", s_base);
    (void)snprintf(s_t_cmd, sizeof(s_t_cmd), "%s/cmd/#", s_base);
    copy_str(s_st.client_id, sizeof(s_st.client_id), s_client_id);
    copy_str(s_st.base, sizeof(s_st.base), s_base);
}

static void session_end(bool graceful)
{
    if (NULL != s_handle) {
        if (s_connected && graceful) {
            (void)pub_str(s_t_status, "offline", true);   /* a will only fires on loss */
        }
        (void)cy_mqtt_disconnect(s_handle);
        (void)cy_mqtt_delete(s_handle);
        s_handle = NULL;
    }
    if (s_connected) {
        printf("[MQTT] disconnected\r\n");
    }
    s_connected = false;
    s_lost = false;
    free(s_ca_active);
    s_ca_active = NULL;
    xQueueReset(s_rxq);
}

static const char *explain(cy_rslt_t r)
{
    if (CY_RSLT_MODULE_SECURE_SOCKETS_HOST_NOT_FOUND == r) {
        return "DNS: broker host not found";
    }
    if (CY_RSLT_MODULE_MQTT_CONNECT_FAIL == r) {
        return (MQTT_TLS_OFF == s_act.tls) ?
               "no answer / refused: check host, port, user, password" :
               "TLS or login failed: check port, TLS mode, CA, user, password";
    }
    if (CY_RSLT_MODULE_MQTT_NOMEM == r) {
        return "out of memory";
    }
    return NULL;
}

static bool session_begin(void)
{
    cy_rslt_t r;
    char err[64];

    if (!s_lib_ready) {
        r = cy_mqtt_init();
        if (CY_RSLT_SUCCESS != r) {
            (void)snprintf(err, sizeof(err), "library init failed 0x%08lx", (unsigned long)r);
            set_state(MQTT_STATE_RETRY, err);
            return false;
        }
        s_lib_ready = true;
    }
    derive_identity();

    memset(&s_broker, 0, sizeof(s_broker));
    s_broker.hostname = s_act.host;
    s_broker.hostname_len = (uint16_t)strlen(s_act.host);
    s_broker.port = s_act.port;

    memset(&s_cred, 0, sizeof(s_cred));
    if (MQTT_TLS_OFF != s_act.tls) {
        if (!is_ip_literal(s_act.host)) {               /* SNI: HiveMQ Cloud needs it */
            s_cred.sni_host_name = s_act.host;
            s_cred.sni_host_name_size = strlen(s_act.host) + 1U;
        }
        if (MQTT_TLS_VERIFY == s_act.tls) {
            if (NULL != s_ca_active) {
                s_cred.root_ca = s_ca_active;
                s_cred.root_ca_size = strlen(s_ca_active) + 1U;
            } else {
                s_cred.root_ca = mqtt_ca_bundle;
                s_cred.root_ca_size = mqtt_ca_bundle_size;
            }
            s_cred.root_ca_verify_mode = CY_AWS_ROOTCA_VERIFY_REQUIRED;
        } else {
            s_cred.root_ca_verify_mode = CY_AWS_ROOTCA_VERIFY_NONE;   /* no root = no check */
        }
        s_cred.root_ca_location = CY_AWS_CERT_KEY_LOCATION_RAM;
        s_cred.cert_key_location = CY_AWS_CERT_KEY_LOCATION_RAM;
    }

    r = cy_mqtt_create(s_netbuf, sizeof(s_netbuf), (MQTT_TLS_OFF != s_act.tls) ? &s_cred : NULL,
                       &s_broker, s_descriptor, &s_handle);
    if (CY_RSLT_SUCCESS != r) {
        s_handle = NULL;
        (void)snprintf(err, sizeof(err), "create failed 0x%08lx", (unsigned long)r);
        set_state(MQTT_STATE_RETRY, err);
        return false;
    }
    (void)cy_mqtt_register_event_callback(s_handle, on_event, NULL);

    memset(&s_will, 0, sizeof(s_will));
    s_will.qos = CY_MQTT_QOS1;
    s_will.retain = true;
    s_will.topic = s_t_status;
    s_will.topic_len = (uint16_t)strlen(s_t_status);
    s_will.payload = s_will_payload;
    s_will.payload_len = strlen(s_will_payload);

    cy_mqtt_connect_info_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.client_id = s_client_id;
    ci.client_id_len = (uint16_t)strlen(s_client_id);
    if ('\0' != s_act.user[0]) {
        ci.username = s_act.user;
        ci.username_len = (uint16_t)strlen(s_act.user);
        ci.password = s_act.pass;
        ci.password_len = (uint16_t)strlen(s_act.pass);
    }
    ci.clean_session = true;
    ci.keep_alive_sec = KEEPALIVE_S;
    ci.will_info = &s_will;

    printf("[MQTT] connecting to %s:%u (%s) as %s\r\n", s_act.host, (unsigned)s_act.port,
           (MQTT_TLS_OFF == s_act.tls) ? "plain" :
           (MQTT_TLS_VERIFY == s_act.tls) ? ((NULL != s_ca_active) ? "TLS, own CA" : "TLS") :
           "TLS, not verified", s_client_id);
    s_lost = false;
    r = cy_mqtt_connect(s_handle, &ci);
    if (CY_RSLT_SUCCESS != r) {
        const char *why = explain(r);
        if (NULL != why) {
            copy_str(err, sizeof(err), why);
        } else {
            (void)snprintf(err, sizeof(err), "connect failed 0x%08lx", (unsigned long)r);
        }
        printf("[MQTT] %s (0x%08lx)\r\n", err, (unsigned long)r);
        (void)cy_mqtt_delete(s_handle);
        s_handle = NULL;
        set_state(MQTT_STATE_RETRY, err);
        return false;
    }
    s_connected = true;
    s_st.connects++;
    s_st.connected_ms = now_ms();
    printf("[MQTT] connected, topics %s/...\r\n", s_base);

    /* announce */
    (void)pub_str(s_t_status, "online", true);
    publish_info();
    if (s_act.ha) {
        ha_announce(false);
    }
    if (s_act.remote_cmd) {
        cy_mqtt_subscribe_info_t sub;
        memset(&sub, 0, sizeof(sub));
        sub.qos = CY_MQTT_QOS1;
        sub.topic = s_t_cmd;
        sub.topic_len = (uint16_t)strlen(s_t_cmd);
        r = cy_mqtt_subscribe(s_handle, &sub, 1U);
        if (CY_RSLT_SUCCESS != r) {
            printf("[MQTT] subscribe %s failed 0x%08lx\r\n", s_t_cmd, (unsigned long)r);
        }
    }
    set_state(MQTT_STATE_CONNECTED, "");
    return s_connected && !s_lost;
}

/*============================================================================*
 * task
 *============================================================================*/
static bool router_link_up(void)
{
    shm_net_t n;
    if (!net_stack_ready() || !shm_read(&app_shm()->net, &n, sizeof(n))) {
        return false;
    }
    return (NET_STATE_CONNECTED == n.state) && ('\0' != n.sta_ip[0]);
}

static void apply_config(void)
{
    mqtt_cfg_t old = s_act;
    bool had_ca = (NULL != s_ca_active);
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    s_act = s_cfg;
    s_dirty = false;
    char *ca = NULL;
    if (NULL != s_ca_pending) {
        ca = malloc(s_ca_pending_len + 1U);
        if (NULL != ca) {
            memcpy(ca, s_ca_pending, s_ca_pending_len + 1U);
        }
    }
    (void)xSemaphoreGive(s_lock);

    if (s_connected && old.ha && !s_act.ha) {
        ha_announce(true);                /* take the entities out of Home Assistant */
    }
    bool same = (0 == memcmp(&old, &s_act, sizeof(old))) && (had_ca == (NULL != ca));
    if (same && (NULL == ca) && s_connected) {
        return;                           /* nothing that needs a reconnect */
    }
    session_end(true);
    s_ca_active = ca;

    s_st.enabled = s_act.enabled ? 1U : 0U;
    s_st.tls = s_act.tls;
    s_st.ha = s_act.ha ? 1U : 0U;
    s_st.port = s_act.port;
    s_st.interval_s = s_act.interval_s;
    copy_str(s_st.host, sizeof(s_st.host), s_act.host);
    s_st.last_error[0] = '\0';
    status_publish();
}

static void mqtt_task(void *arg)
{
    (void)arg;
    uint32_t backoff = BACKOFF_MIN_MS;
    uint32_t next_try = 0U, next_tel = 0U, last_vis = 0U, last_vis_id = 0U;
    uint8_t  last_vis_state = VIS_STATE_OFF;

    s_dirty = true;                       /* apply the boot configuration */
    for (;;) {
        if (s_dirty) {
            apply_config();
            next_try = 0U;
            backoff = BACKOFF_MIN_MS;
        }
        if (!s_act.enabled) {
            session_end(true);
            if (MQTT_STATE_OFF != s_st.state) {
                set_state(MQTT_STATE_OFF, NULL);
            }
            vTaskDelay(pdMS_TO_TICKS(LOOP_MS));
            continue;
        }
        if (!router_link_up()) {
            session_end(false);
            if (MQTT_STATE_WAIT_NET != s_st.state) {
                set_state(MQTT_STATE_WAIT_NET, NULL);
            }
            vTaskDelay(pdMS_TO_TICKS(LOOP_MS));
            continue;
        }
        if (!s_connected) {
            if ((int32_t)(now_ms() - next_try) < 0) {
                vTaskDelay(pdMS_TO_TICKS(LOOP_MS));
                continue;
            }
            set_state(MQTT_STATE_CONNECTING, NULL);
            if (!session_begin()) {
                if (MQTT_STATE_CONNECTED == s_st.state) {
                    set_state(MQTT_STATE_RETRY, "connection lost right after connecting");
                }
                session_end(false);
                next_try = now_ms() + backoff;
                printf("[MQTT] retry in %lu s\r\n", (unsigned long)(backoff / 1000U));
                backoff = (backoff * 2U > BACKOFF_MAX_MS) ? BACKOFF_MAX_MS : backoff * 2U;
                continue;
            }
            backoff = BACKOFF_MIN_MS;
            next_tel = now_ms();          /* first telemetry right away */
            last_vis_id = 0U;
        }

        /* connected: commands, telemetry, vision */
        if (pdTRUE == xQueueReceive(s_rxq, &s_rx, pdMS_TO_TICKS(LOOP_MS))) {
            handle_command(&s_rx);
        }
        uint32_t t = now_ms();
        if (!s_lost) {
            publish_events();
            publish_ai(false);
        }
        if (!s_lost && ((int32_t)(t - next_tel) >= 0)) {
            next_tel = t + ((uint32_t)s_act.interval_s * 1000U);
            publish_telemetry();
        }
        const shm_vision_t *v = &app_shm()->vision;    /* two words, read directly */
        uint8_t vst = v->state;
        uint32_t vid = v->result_id;
        bool vis_changed = (VIS_STATE_RUNNING == vst) && (vid != last_vis_id) &&
                           ((t - last_vis) >= VISION_MIN_GAP_MS);
        if (!s_lost && (vis_changed || (vst != last_vis_state))) {
            publish_vision();
            last_vis = t;
            last_vis_id = vid;
            last_vis_state = vst;
        }
        if (s_lost) {
            set_state(MQTT_STATE_RETRY, "connection lost");
            session_end(false);
            next_try = now_ms() + 2000U;
        }
        status_publish();
    }
}

bool mqtt_client_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_rxq = xQueueCreate(RX_QUEUE_LEN, sizeof(rx_msg_t));
    s_evq = xQueueCreate(4U, sizeof(ev_msg_t));
    if ((NULL == s_lock) || (NULL == s_rxq) || (NULL == s_evq)) {
        return false;
    }
    s_cfg.enabled = (0 != MQTT_ENABLE);
    s_cfg.ha = (0 != MQTT_HA_DISCOVERY);
    s_cfg.remote_cmd = (0 != MQTT_REMOTE_CMD);
    s_cfg.tls = (uint8_t)MQTT_TLS;
    s_cfg.port = (uint16_t)MQTT_PORT;
    s_cfg.interval_s = (uint16_t)MQTT_INTERVAL_S;
    copy_str(s_cfg.host, sizeof(s_cfg.host), MQTT_HOST);
    copy_str(s_cfg.user, sizeof(s_cfg.user), MQTT_USERNAME);
    copy_str(s_cfg.pass, sizeof(s_cfg.pass), MQTT_PASSWORD);
    copy_str(s_cfg.client_id, sizeof(s_cfg.client_id), MQTT_CLIENT_ID);
    copy_str(s_cfg.base, sizeof(s_cfg.base), MQTT_BASE_TOPIC);
    s_act.enabled = false;
    return pdPASS == xTaskCreate(mqtt_task, "mqtt", MQTT_TASK_STACK, NULL, MQTT_TASK_PRIO, NULL);
}
