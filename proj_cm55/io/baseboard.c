/*******************************************************************************
 * baseboard.c — CapSense controller and DFR0522 RGB matrix (CM55, GFX task)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * CapSense frame formats are documented in the TESAIoT SDK chapter J7
 * ("The QWA309 base board"). The RGB matrix is a register file at 0x10:
 * 0x02 FUNC (1 clear, 8 pixel, 9 fill), 0x03 COLOR, 0x04 X, 0x05 Y — writing
 * just those five bytes (not DFRobot's 51-byte buffer) keeps a pixel ~0.15 ms.
 ******************************************************************************/
#include "baseboard.h"
#include "hdr_i2c.h"

#include <string.h>

/*============================================================================*
 * CapSense (PSoC 4000T @ 0x08)
 *============================================================================*/
#define CAPS_ADDR            (0x08U)
#define CAPS_READ_LEN        (6U)
#define CAPS_MARKER          (0xC5U)
#define CAPS_ST_BTN0         (0x01U)
#define CAPS_ST_BTN1         (0x20U)
#define CAPS_SLIDER_NONE     (0xFFFFU)
#define CAPS_BACKOFF_TICKS   (10U)       /* 10 x 50 ms after a failed read */

static capsense_state_t s_caps;
static uint8_t s_idle0, s_idle1;
static bool    s_have_idle;
static uint8_t s_backoff;

static uint8_t legacy_norm(uint8_t raw)
{
    if ((raw >= 0x30U) && (raw <= 0x39U)) { return (uint8_t)(raw - 0x30U); } /* '0'..'9' */
    if ((raw >= 30U) && (raw <= 32U))     { return (uint8_t)(raw - 30U); }
    if (raw <= 2U)                        { return raw; }
    return 1U;
}

static bool caps_read_decode(void)
{
    uint8_t b[CAPS_READ_LEN] = { 0 };
    if (!hdr_i2c_read(CAPS_ADDR, b, CAPS_READ_LEN)) {
        return false;
    }
    if ((CAPS_MARKER == b[0]) && ((0x0DU == b[1]) || (0x0EU == b[1]))) {
        uint16_t sl = (uint16_t)((uint16_t)b[4] | ((uint16_t)b[5] << 8));
        s_caps.proto          = b[1];
        s_caps.btn0           = (0U != (b[3] & CAPS_ST_BTN0)) ? 1U : 0U;
        s_caps.btn1           = (0U != (b[3] & CAPS_ST_BTN1)) ? 1U : 0U;
        s_caps.switches       = (uint8_t)((b[3] >> 1) & 0x0FU);
        s_caps.slider_touched = (CAPS_SLIDER_NONE != sl);
        s_caps.slider         = s_caps.slider_touched ? (uint8_t)((sl > 100U) ? 100U : sl) : 0U;
    } else {
        /* Legacy 3-byte frame: a button is "pressed" when its byte differs
         * from the idle value captured at the first read. */
        uint8_t n0 = legacy_norm(b[0]), n1 = legacy_norm(b[1]);
        if (!s_have_idle) {
            s_idle0 = n0;
            s_idle1 = n1;
            s_have_idle = true;
        }
        s_caps.proto          = 0U;
        s_caps.btn0           = (n0 != s_idle0) ? 1U : 0U;
        s_caps.btn1           = (n1 != s_idle1) ? 1U : 0U;
        s_caps.switches       = 0U;
        s_caps.slider         = (b[2] > 100U) ? 100U : b[2];
        s_caps.slider_touched = (0U != b[2]);
    }
    return true;
}

void capsense_probe(void)
{
    memset(&s_caps, 0, sizeof(s_caps));
    s_caps.answered = caps_read_decode();
    s_caps.live     = s_caps.answered;
}

void capsense_poll(void)
{
    if (!s_caps.answered) {
        return;                    /* probed once at boot; SW12 + restart to enable */
    }
    if (s_backoff > 0U) {
        s_backoff--;
        return;
    }
    s_caps.live = caps_read_decode();
    if (!s_caps.live) {
        s_backoff = CAPS_BACKOFF_TICKS;
    }
}

const capsense_state_t *capsense_get(void)
{
    return &s_caps;
}

/*============================================================================*
 * DFR0522 RGB matrix (@ 0x10)
 *============================================================================*/
#define RGB_ADDR             (0x10U)
#define RGB_REG_FUNC         (0x02U)
#define RGB_FN_CLEAR         (0x01U)
#define RGB_FN_PIXEL         (0x08U)
#define RGB_FN_FILL          (0x09U)
#define RGB_MAX_WRITES_FRAME (48U)       /* bound the bus time per call */

static uint8_t s_shadow[RGB_W * RGB_H];
static bool    s_shadow_ok;
static bool    s_rgb_present;

static bool rgb_cmd(uint8_t fn, uint8_t color, uint8_t x, uint8_t y)
{
    const uint8_t tx[5] = { RGB_REG_FUNC, fn, color, x, y };
    return hdr_i2c_write(RGB_ADDR, tx, sizeof(tx));
}

bool rgb_probe(void)
{
    s_rgb_present = rgb_clear();
    return s_rgb_present;
}

bool rgb_present(void)
{
    return s_rgb_present;
}

bool rgb_clear(void)
{
    bool ok = rgb_cmd(RGB_FN_CLEAR, 0U, 0U, 0U);
    if (ok) {
        memset(s_shadow, 0, sizeof(s_shadow));
        s_shadow_ok = true;
    }
    return ok;
}

bool rgb_fill(uint8_t color)
{
    if ((0U == color) || (color > 7U)) {
        return rgb_clear();
    }
    bool ok = rgb_cmd(RGB_FN_FILL, color, 0U, 0U);
    if (ok) {
        memset(s_shadow, color, sizeof(s_shadow));
        s_shadow_ok = true;
    }
    return ok;
}

bool rgb_pixel(uint8_t x, uint8_t y, uint8_t color)
{
    if ((x >= RGB_W) || (y >= RGB_H) || (color > 7U)) {
        return false;
    }
    bool ok = rgb_cmd(RGB_FN_PIXEL, color, x, y);
    if (ok) {
        s_shadow[(y * RGB_W) + x] = color;
    }
    return ok;
}

bool rgb_frame(const uint8_t frame[RGB_W * RGB_H])
{
    if (!s_shadow_ok && !rgb_clear()) {
        return false;
    }
    uint32_t writes = 0U;
    for (uint32_t i = 0U; (i < (RGB_W * RGB_H)) && (writes < RGB_MAX_WRITES_FRAME); i++) {
        if (frame[i] != s_shadow[i]) {
            if (!rgb_pixel((uint8_t)(i % RGB_W), (uint8_t)(i / RGB_W), frame[i])) {
                s_shadow_ok = false;
                return false;
            }
            writes++;
        }
    }
    return true;
}
