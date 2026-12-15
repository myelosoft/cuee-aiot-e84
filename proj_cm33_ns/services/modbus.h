/*******************************************************************************
 * modbus.h — Modbus RTU master on the RS-485 port (CM33)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Polls up to 16 "points" (one value each from a slave), keeps the last value
 * for the web page, MQTT telemetry and the rules (mb1..mb8), and runs manual
 * requests and bus scans for the web page's Modbus tools.
 *
 * Port settings (form, saved as "modbus"):
 *   en=0|1  baud=9600  parity=N|E|O  stop=1|2  tmo=300 (ms)  mqttw=0|1
 * Points (one per line, saved as "mbpts"):
 *   name=temp&slave=1&fc=4&addr=1&type=s16&scale=0.1&unit=°C&every=2
 *   fc 1/2 (bits), 3/4 (registers); type u16 s16 u32 s32 f32 u32sw s32sw f32sw bit
 ******************************************************************************/
#ifndef MODBUS_H
#define MODBUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "mb_proto.h"

#define MB_POINTS_MAX   (16U)
#define MB_NAME_LEN     (16U)

bool modbus_start(void);

const char *modbus_set_port(const char *form, bool save);     /* NULL = ok */
const char *modbus_set_points(const char *text, bool save);
bool modbus_mqtt_writes_allowed(void);

/* Blocking: run one request between polls; res->err as mb_parse. tx/rx hex
 * of the exchange (may be NULL). */
const char *modbus_request(const mb_req_t *rq, mb_res_t *res, char *tx_hex, char *rx_hex, size_t hex_cap);
/* Parse a form (slave, fc, addr, count | value | values=1,2,3), run it and
 * write {"ok","error","tx","rx","values"}; *code is the HTTP status. */
size_t modbus_request_json(const char *form, bool write_only, char *out, size_t cap, int *code);
const char *modbus_scan(uint8_t from, uint8_t to, uint8_t fc, uint16_t addr);

size_t modbus_json(char *out, size_t cap);           /* everything for the page */
size_t modbus_values_json(char *out, size_t cap);    /* {"name":value,...} for telemetry */
size_t modbus_points_text(char *out, size_t cap);

uint32_t    modbus_point_count(void);
const char *modbus_point_name(uint32_t i);          /* "" if none */
bool        modbus_point_value(uint32_t i, float *v); /* false: no fresh value */

void modbus_fmt_num(char *out, size_t cap, double v); /* no %f in nano printf */

#endif /* MODBUS_H */
