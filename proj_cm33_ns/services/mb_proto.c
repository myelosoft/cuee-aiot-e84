/*******************************************************************************
 * mb_proto.c — Modbus RTU frames: build, check, decode
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "mb_proto.h"

#include <string.h>

static const char *const k_types[MB_T_COUNT] = {
    "u16", "s16", "u32", "s32", "f32", "u32sw", "s32sw", "f32sw", "bit",
};

const char *mb_type_name(mb_type_t t)
{
    return ((uint32_t)t < MB_T_COUNT) ? k_types[t] : "?";
}

int mb_type_find(const char *name)
{
    for (uint32_t i = 0U; i < MB_T_COUNT; i++) {
        if ((NULL != name) && (0 == strcmp(name, k_types[i]))) {
            return (int)i;
        }
    }
    return -1;
}

const char *mb_err_text(int err)
{
    switch (err) {
    case 0:            return "ok";
    case 1:            return "exception 1: illegal function";
    case 2:            return "exception 2: illegal data address";
    case 3:            return "exception 3: illegal data value";
    case 4:            return "exception 4: slave device failure";
    case 5:            return "exception 5: acknowledge (busy)";
    case 6:            return "exception 6: slave device busy";
    case MB_E_TIMEOUT: return "no answer (timeout)";
    case MB_E_CRC:     return "bad CRC (noise, wrong baud/parity?)";
    case MB_E_SHORT:   return "answer too short";
    case MB_E_SLAVE:   return "answer from another slave";
    case MB_E_FC:      return "answer has another function code";
    case MB_E_LEN:     return "answer has the wrong length";
    case MB_E_ECHO:    return "no echo: is SW14 ON?";
    case MB_E_PORT:    return "RS-485 port not open";
    case MB_E_ARG:     return "bad request";
    default:           return (err > 0) ? "exception" : "error";
    }
}

uint16_t mb_crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFU;
    for (size_t i = 0U; i < n; i++) {
        crc ^= p[i];
        for (uint32_t b = 0U; b < 8U; b++) {
            crc = (0U != (crc & 1U)) ? (uint16_t)((crc >> 1) ^ 0xA001U) : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

static size_t put_crc(uint8_t *f, size_t n)
{
    uint16_t c = mb_crc16(f, n);
    f[n] = (uint8_t)(c & 0xFFU);                 /* CRC goes low byte first */
    f[n + 1U] = (uint8_t)(c >> 8);
    return n + 2U;
}

size_t mb_build(const mb_req_t *rq, uint8_t *f, size_t cap, size_t *expect)
{
    size_t n = 0U;
    *expect = 0U;
    if ((NULL == rq) || (cap < (9U + (2U * MB_MAX_REGS))) || (rq->slave > 247U)) {
        return 0U;
    }
    bool is_write = (5U == rq->fc) || (6U == rq->fc) || (16U == rq->fc);
    if ((0U == rq->slave) && !is_write) {
        return 0U;                               /* nobody answers a broadcast read */
    }
    f[n++] = rq->slave;
    f[n++] = rq->fc;
    f[n++] = (uint8_t)(rq->addr >> 8);
    f[n++] = (uint8_t)(rq->addr & 0xFFU);
    switch (rq->fc) {
    case 1: case 2:
        if ((0U == rq->count) || (rq->count > (MB_MAX_REGS * 2U))) {
            return 0U;
        }
        f[n++] = (uint8_t)(rq->count >> 8);
        f[n++] = (uint8_t)(rq->count & 0xFFU);
        *expect = 5U + (((size_t)rq->count + 7U) / 8U);
        break;
    case 3: case 4:
        if ((0U == rq->count) || (rq->count > MB_MAX_REGS)) {
            return 0U;
        }
        f[n++] = (uint8_t)(rq->count >> 8);
        f[n++] = (uint8_t)(rq->count & 0xFFU);
        *expect = 5U + (2U * (size_t)rq->count);
        break;
    case 5:
        f[n++] = (0U != rq->values[0]) ? 0xFFU : 0x00U;
        f[n++] = 0x00U;
        *expect = 8U;
        break;
    case 6:
        f[n++] = (uint8_t)(rq->values[0] >> 8);
        f[n++] = (uint8_t)(rq->values[0] & 0xFFU);
        *expect = 8U;
        break;
    case 16:
        if ((0U == rq->count) || (rq->count > MB_MAX_REGS)) {
            return 0U;
        }
        f[n++] = (uint8_t)(rq->count >> 8);
        f[n++] = (uint8_t)(rq->count & 0xFFU);
        f[n++] = (uint8_t)(2U * rq->count);
        for (uint32_t i = 0U; i < rq->count; i++) {
            f[n++] = (uint8_t)(rq->values[i] >> 8);
            f[n++] = (uint8_t)(rq->values[i] & 0xFFU);
        }
        *expect = 8U;
        break;
    default:
        return 0U;
    }
    if (0U == rq->slave) {
        *expect = 0U;                            /* broadcast: no answer */
    }
    return put_crc(f, n);
}

int mb_parse(const mb_req_t *rq, const uint8_t *rx, size_t n, mb_res_t *res)
{
    memset(res, 0, sizeof(*res));
    if (0U == n) {
        return res->err = MB_E_TIMEOUT;
    }
    if (n < 5U) {
        return res->err = MB_E_SHORT;
    }
    uint16_t crc = (uint16_t)(rx[n - 2U] | ((uint16_t)rx[n - 1U] << 8));
    if (mb_crc16(rx, n - 2U) != crc) {
        return res->err = MB_E_CRC;
    }
    if (rx[0] != rq->slave) {
        return res->err = MB_E_SLAVE;
    }
    if (rx[1] == (uint8_t)(rq->fc | 0x80U)) {
        return res->err = (int)rx[2];            /* Modbus exception */
    }
    if (rx[1] != rq->fc) {
        return res->err = MB_E_FC;
    }
    switch (rq->fc) {
    case 1: case 2: {
        size_t bytes = ((size_t)rq->count + 7U) / 8U;
        if ((rx[2] != bytes) || (n != (5U + bytes))) {
            return res->err = MB_E_LEN;
        }
        for (uint32_t i = 0U; i < rq->count; i++) {
            res->regs[i] = (uint16_t)((rx[3U + (i / 8U)] >> (i % 8U)) & 1U);
        }
        res->n = rq->count;
        break;
    }
    case 3: case 4:
        if ((rx[2] != (2U * rq->count)) || (n != (5U + (2U * (size_t)rq->count)))) {
            return res->err = MB_E_LEN;
        }
        for (uint32_t i = 0U; i < rq->count; i++) {
            res->regs[i] = (uint16_t)(((uint16_t)rx[3U + (2U * i)] << 8) | rx[4U + (2U * i)]);
        }
        res->n = rq->count;
        break;
    default:                                     /* 5, 6, 16: echo of address + value/count */
        if ((n != 8U) || (rx[2] != (uint8_t)(rq->addr >> 8)) || (rx[3] != (uint8_t)(rq->addr & 0xFFU))) {
            return res->err = MB_E_LEN;
        }
        break;
    }
    return res->err = 0;
}

uint16_t mb_type_regs(mb_type_t t)
{
    return ((MB_T_U16 == t) || (MB_T_S16 == t) || (MB_T_BIT == t)) ? 1U : 2U;
}

bool mb_decode(mb_type_t t, const uint16_t *r, uint16_t n, double *out)
{
    if ((NULL == r) || (n < mb_type_regs(t))) {
        return false;
    }
    uint32_t hi = r[0], lo = (n > 1U) ? r[1] : 0U;
    if ((MB_T_U32SW == t) || (MB_T_S32SW == t) || (MB_T_F32SW == t)) {
        uint32_t x = hi;
        hi = lo;
        lo = x;
    }
    uint32_t w = (hi << 16) | lo;
    switch (t) {
    case MB_T_U16: case MB_T_BIT: *out = (double)r[0];                   break;
    case MB_T_S16:                *out = (double)(int16_t)r[0];          break;
    case MB_T_U32: case MB_T_U32SW: *out = (double)w;                   break;
    case MB_T_S32: case MB_T_S32SW: *out = (double)(int32_t)w;          break;
    case MB_T_F32: case MB_T_F32SW: {
        float f;
        memcpy(&f, &w, sizeof(f));
        if (!(f == f)) {
            return false;                        /* NaN */
        }
        *out = (double)f;
        break;
    }
    default:
        return false;
    }
    return true;
}
