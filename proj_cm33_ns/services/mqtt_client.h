/*******************************************************************************
 * mqtt_client.h — MQTT client (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Topics (<base> defaults to cuee/e84-<last 6 hex digits of the MAC>)
 *   <base>/status       "online" / "offline" (retained; offline = last will)
 *   <base>/info         firmware, IP, MAC, dashboard URL (retained)
 *   <base>/telemetry    every sensor as one flat JSON object, every N s
 *   <base>/vision       detections / top-5 while the camera runs (max 1/s)
 *   <base>/cmd/<api>    commands = the web API without "/api/", payload as
 *                       form ("i=0&on=1") or flat JSON ({"i":0,"on":1})
 *   <base>/reply/<api>  the JSON answer to each command
 *   <base>/event        rule notifications (rules.c "mqtt" action)
 *   homeassistant/...   discovery messages when Home Assistant mode is on
 *
 * The task owns the connection; other tasks only change the configuration,
 * which is applied by reconnecting.
 ******************************************************************************/
#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MQTT_TLS_OFF          (0U)
#define MQTT_TLS_VERIFY       (1U)
#define MQTT_TLS_NO_VERIFY    (2U)

#define MQTT_CUSTOM_CA_MAX    (4096U)     /* PEM, one or more certificates */

typedef struct {
    bool     enabled;
    bool     ha;                 /* Home Assistant discovery */
    bool     remote_cmd;         /* accept <base>/cmd/... */
    uint8_t  tls;                /* MQTT_TLS_* */
    uint16_t port;
    uint16_t interval_s;
    char     host[64];
    char     user[64];
    char     pass[96];
    char     client_id[48];      /* "" = derived from the MAC */
    char     base[64];           /* "" = derived from the MAC */
} mqtt_cfg_t;

bool mqtt_client_start(void);

/* Copy of the configuration as last set (password included). */
void mqtt_get_config(mqtt_cfg_t *out);

/* Validate and apply. Returns NULL on success, else a short reason. */
const char *mqtt_set_config(const mqtt_cfg_t *cfg);

void mqtt_request_enable(bool on);

/* Custom CA (PEM) used instead of the built-in roots when TLS verify is on.
 * len 0 removes it. Returns NULL on success, else a short reason. */
const char *mqtt_set_custom_ca(const char *pem, size_t len);
bool        mqtt_has_custom_ca(void);

/* Queue a rule event for <base>/event (JSON: rule, text, time, ts). Returns
 * false when the queue is full or MQTT is not running; never blocks. */
bool mqtt_event(const char *rule, const char *text);

#endif /* MQTT_CLIENT_H */
