/*******************************************************************************
 * mb_proto.h — Modbus RTU frames: build, check, decode (no I/O, host-testable)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#ifndef MB_PROTO_H
#define MB_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MB_MAX_REGS     (32U)      /* per request, read or write          */
#define MB_FRAME_MAX    (256U)

/* how a point's registers become a number */
typedef enum {
    MB_T_U16 = 0, MB_T_S16, MB_T_U32, MB_T_S32, MB_T_F32,   /* high word first (Modbus usual) */
    MB_T_U32SW, MB_T_S32SW, MB_T_F32SW,                       /* low word first ("swapped")      */
    MB_T_BIT,                                                 /* coils / discrete inputs (FC1/2) */
    MB_T_COUNT
} mb_type_t;

typedef struct {
    uint8_t  slave;          /* 1..247 (0 = broadcast, writes only)  */
    uint8_t  fc;             /* 1 2 3 4 5 6 16                       */
    uint16_t addr;           /* 0-based register / coil address      */
    uint16_t count;          /* reads: how many; FC16: how many      */
    uint16_t values[MB_MAX_REGS];   /* FC5/6: values[0]; FC16: count of them */
} mb_req_t;

typedef struct {
    int      err;            /* 0 ok, >0 Modbus exception code, <0 MB_E_* */
    uint16_t n;              /* registers or bits returned           */
    uint16_t regs[MB_MAX_REGS * 2U];   /* FC1/2: one bit per entry   */
} mb_res_t;

enum {
    MB_E_TIMEOUT = -1, MB_E_CRC = -2, MB_E_SHORT = -3, MB_E_SLAVE = -4, MB_E_FC = -5,
    MB_E_LEN = -6, MB_E_ECHO = -7, MB_E_PORT = -8, MB_E_ARG = -9,
};

uint16_t mb_crc16(const uint8_t *p, size_t n);

/* Request frame into out (>= 8 + 2*MB_MAX_REGS bytes). Returns its length and
 * in *expect the length of a normal answer, or 0 for a bad request. */
size_t mb_build(const mb_req_t *rq, uint8_t *out, size_t cap, size_t *expect);

/* Check an answer to rq and fill res. Returns res->err. */
int mb_parse(const mb_req_t *rq, const uint8_t *rx, size_t n, mb_res_t *res);

/* Registers needed for a type; value from registers (res->regs) */
uint16_t mb_type_regs(mb_type_t t);
bool mb_decode(mb_type_t t, const uint16_t *regs, uint16_t n, double *out);

const char *mb_type_name(mb_type_t t);
int mb_type_find(const char *name);         /* -1 if unknown */
const char *mb_err_text(int err);

#endif /* MB_PROTO_H */
