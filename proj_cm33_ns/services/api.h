/*******************************************************************************
 * api.h — JSON API shared by the web server and MQTT (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * One table of endpoints serves both transports, so a command behaves the
 * same whether it arrives as POST /api/led?i=0&on=1 or as MQTT
 * <base>/cmd/led with payload i=0&on=1. Calls are serialised by a mutex.
 ******************************************************************************/
#ifndef API_H
#define API_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    API_FROM_HTTP = 0,
    API_FROM_MQTT = 1,      /* Wi-Fi, MQTT, storage settings are refused (403) */
    API_FROM_BOOT = 2,      /* replaying saved settings: applied, not saved again */
    API_FROM_RULE = 3,      /* the rules engine: same limits as MQTT */
} api_origin_t;

void api_init(void);

/* Run one endpoint. `path` is "/api/...", `query` and `body` hold
 * "a=1&b=2" (either may be NULL). The JSON answer goes to out (always
 * NUL-terminated); *out_len gets its length. Returns an HTTP status code. */
int api_call(api_origin_t from, bool is_post, const char *path, const char *query,
             const char *body, char *out, size_t cap, size_t *out_len);

/* Flat, readable JSON of every sensor for MQTT telemetry. Returns length. */
size_t api_telemetry(char *out, size_t cap);

/* Convert a flat JSON object ({"i":0,"on":true,"toast":"hi"}) to
 * "i=0&on=1&toast=hi" (values URL-encoded). Returns false if it is not a
 * flat object. Text that does not start with '{' is copied unchanged. */
bool api_json_to_form(const char *in, char *out, size_t cap);

/* Form helpers ("a=1&b=2", URL-encoded values).
 * api_form_get: value of key (decoded) into out; false if absent.
 * api_form_add: append "&key=value" (encoded), returns new length. */
bool   api_form_get(const char *form, const char *key, char *out, size_t cap);
size_t api_form_add(char *buf, size_t cap, size_t len, const char *key, const char *value);

/* Re-apply settings saved on the flash (MQTT, CA, rules). Call once at boot. */
void api_load_saved(void);

#endif /* API_H */
