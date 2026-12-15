/*******************************************************************************
 * sensors_i2c.c — BMI270, DPS368, SHT40 register-level drivers (SCB0)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register maps and conversions from the Bosch / Infineon / Sensirion
 * datasheets. Board quirks (BMI270 retry, DPS368 temperature fix-up) were
 * learned from the TESAIoT SDK drivers (Apache-2.0), see docs/CREDITS.md.
 ******************************************************************************/
#include "sensors.h"
#include "i2c_bus.h"
#include "bmi270_config_data.h"     /* Bosch BSD-3-Clause config blob */

#include "FreeRTOS.h"
#include "task.h"

#define GRAVITY             (9.80665f)

/*============================================================================*
 * BMI270
 *============================================================================*/
#define BMI_CHIP_ID         (0x00U)
#define BMI_ACC_X_LSB       (0x0CU)
#define BMI_INTERNAL_STATUS (0x21U)
#define BMI_TEMP_LSB        (0x22U)
#define BMI_ACC_CONF        (0x40U)
#define BMI_ACC_RANGE       (0x41U)
#define BMI_GYR_CONF        (0x42U)
#define BMI_GYR_RANGE       (0x43U)
#define BMI_INIT_CTRL       (0x59U)
#define BMI_INIT_ADDR_0     (0x5BU)
#define BMI_INIT_DATA       (0x5EU)
#define BMI_PWR_CONF        (0x7CU)
#define BMI_PWR_CTRL        (0x7DU)
#define BMI_CMD             (0x7EU)
#define BMI_CHIP_ID_VAL     (0x24U)

#define BMI_ACC_LSB_PER_G   (4096.0f)   /* +/-8 g  */
#define BMI_GYR_LSB_PER_DPS (16.4f)     /* +/-2000 */

static bool s_bmi_ok;

static bool bmi_upload_config(void)
{
    for (uint16_t i = 0U; i < BMI270_CONFIG_FILE_SIZE; i += 32U) {
        uint16_t word = (uint16_t)(i / 2U);
        uint8_t addr[2] = { (uint8_t)(word & 0x0FU), (uint8_t)((word >> 4) & 0xFFU) };
        if (!i2c_bus_write_reg(BMI270_ADDR, BMI_INIT_ADDR_0, addr, 2U)) {
            return false;
        }
        uint16_t n = (uint16_t)(BMI270_CONFIG_FILE_SIZE - i);
        if (n > 32U) {
            n = 32U;
        }
        if (!i2c_bus_write_reg(BMI270_ADDR, BMI_INIT_DATA, &bmi270_config_file[i], n)) {
            return false;
        }
    }
    return true;
}

static bool bmi_try_init(void)
{
    uint8_t v = 0U;
    if (!i2c_bus_write_byte(BMI270_ADDR, BMI_CMD, 0xB6U)) {      /* soft reset */
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(3));
    if (!i2c_bus_read_byte(BMI270_ADDR, BMI_CHIP_ID, &v) || (BMI_CHIP_ID_VAL != v)) {
        return false;
    }
    if (!i2c_bus_write_byte(BMI270_ADDR, BMI_PWR_CONF, 0x00U)) {  /* adv. power save off */
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(1));
    if (!i2c_bus_write_byte(BMI270_ADDR, BMI_INIT_CTRL, 0x00U) ||
        !bmi_upload_config() ||
        !i2c_bus_write_byte(BMI270_ADDR, BMI_INIT_CTRL, 0x01U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(25));
    if (!i2c_bus_read_byte(BMI270_ADDR, BMI_INTERNAL_STATUS, &v) || (0x01U != (v & 0x0FU))) {
        return false;
    }
    return i2c_bus_write_byte(BMI270_ADDR, BMI_ACC_CONF, 0xA8U) &&   /* 100 Hz, perf  */
           i2c_bus_write_byte(BMI270_ADDR, BMI_ACC_RANGE, 0x02U) &&  /* +/-8 g        */
           i2c_bus_write_byte(BMI270_ADDR, BMI_GYR_CONF, 0xA9U) &&   /* 200 Hz        */
           i2c_bus_write_byte(BMI270_ADDR, BMI_GYR_RANGE, 0x00U) &&  /* +/-2000 dps   */
           i2c_bus_write_byte(BMI270_ADDR, BMI_PWR_CTRL, 0x0EU) &&   /* acc+gyr+temp  */
           i2c_bus_write_byte(BMI270_ADDR, BMI_PWR_CONF, 0x02U);
}

bool bmi270_init(void)
{
    /* The 8 KB blob upload occasionally hiccups right after boot; the whole
     * sequence starts with a soft reset, so retrying is always safe. */
    for (uint32_t attempt = 0U; (attempt < 4U) && !s_bmi_ok; attempt++) {
        s_bmi_ok = bmi_try_init();
        if (!s_bmi_ok) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return s_bmi_ok;
}

bool bmi270_read(float acc[3], float gyr[3], float *temp_c)
{
    uint8_t d[12];
    if (!s_bmi_ok || !i2c_bus_read_reg(BMI270_ADDR, BMI_ACC_X_LSB, d, sizeof(d))) {
        return false;
    }
    for (uint32_t i = 0U; i < 3U; i++) {
        int16_t a = (int16_t)((uint16_t)d[2U * i] | ((uint16_t)d[2U * i + 1U] << 8));
        int16_t g = (int16_t)((uint16_t)d[6U + 2U * i] | ((uint16_t)d[6U + 2U * i + 1U] << 8));
        acc[i] = ((float)a / BMI_ACC_LSB_PER_G) * GRAVITY;
        gyr[i] = (float)g / BMI_GYR_LSB_PER_DPS;
    }
    if (NULL != temp_c) {
        uint8_t t[2];
        if (i2c_bus_read_reg(BMI270_ADDR, BMI_TEMP_LSB, t, 2U)) {
            int16_t raw = (int16_t)((uint16_t)t[0] | ((uint16_t)t[1] << 8));
            *temp_c = 23.0f + ((float)raw / 512.0f);
        }
    }
    return true;
}

/*============================================================================*
 * DPS368
 *============================================================================*/
#define DPS_PSR_B2          (0x00U)
#define DPS_TMP_B2          (0x03U)
#define DPS_PRS_CFG         (0x06U)
#define DPS_TMP_CFG         (0x07U)
#define DPS_MEAS_CFG        (0x08U)
#define DPS_CFG_REG         (0x09U)
#define DPS_RESET           (0x0CU)
#define DPS_PRODUCT_ID      (0x0DU)
#define DPS_COEF            (0x10U)
#define DPS_COEF_SRCE       (0x28U)
#define DPS_OSR_8           (0x03U)
#define DPS_KT_8X           (7864320.0f)    /* scale factor for 8x oversampling */

typedef struct {
    int32_t c0, c1, c00, c10, c01, c11, c20, c21, c30;
} dps_coef_t;

static dps_coef_t s_dps;
static bool       s_dps_ok;

static int32_t twos(uint32_t v, uint8_t bits)
{
    return ((v & (1UL << (bits - 1U))) != 0U) ? (int32_t)(v | (~0UL << bits)) : (int32_t)v;
}

bool dps368_init(void)
{
    uint8_t id = 0U, src = 0U, c[18];

    (void)i2c_bus_write_byte(DPS368_ADDR, DPS_RESET, 0x89U);
    vTaskDelay(pdMS_TO_TICKS(45));
    if (!i2c_bus_read_byte(DPS368_ADDR, DPS_PRODUCT_ID, &id) || (0x10U != (id & 0xF0U))) {
        return false;
    }
    if (!i2c_bus_read_reg(DPS368_ADDR, DPS_COEF, c, sizeof(c))) {
        return false;
    }
    s_dps.c0  = twos(((uint32_t)c[0] << 4) | (c[1] >> 4), 12);
    s_dps.c1  = twos(((uint32_t)(c[1] & 0x0FU) << 8) | c[2], 12);
    s_dps.c00 = twos(((uint32_t)c[3] << 12) | ((uint32_t)c[4] << 4) | (c[5] >> 4), 20);
    s_dps.c10 = twos(((uint32_t)(c[5] & 0x0FU) << 16) | ((uint32_t)c[6] << 8) | c[7], 20);
    s_dps.c01 = twos(((uint32_t)c[8] << 8) | c[9], 16);
    s_dps.c11 = twos(((uint32_t)c[10] << 8) | c[11], 16);
    s_dps.c20 = twos(((uint32_t)c[12] << 8) | c[13], 16);
    s_dps.c21 = twos(((uint32_t)c[14] << 8) | c[15], 16);
    s_dps.c30 = twos(((uint32_t)c[16] << 8) | c[17], 16);

    (void)i2c_bus_read_byte(DPS368_ADDR, DPS_COEF_SRCE, &src);
    uint8_t tmp_cfg = DPS_OSR_8 | (((src & 0x80U) != 0U) ? 0x80U : 0x00U);
    if (!i2c_bus_write_byte(DPS368_ADDR, DPS_PRS_CFG, DPS_OSR_8) ||
        !i2c_bus_write_byte(DPS368_ADDR, DPS_TMP_CFG, tmp_cfg) ||
        !i2c_bus_write_byte(DPS368_ADDR, DPS_CFG_REG, 0x00U)) {     /* no shift at 8x */
        return false;
    }
    /* Vendor "temperature anomaly" fix (Infineon DPS3xx drivers): without it
     * the part can report 60 degC+ after a soft reset. Best effort. */
    (void)i2c_bus_write_byte(DPS368_ADDR, 0x0EU, 0xA5U);
    (void)i2c_bus_write_byte(DPS368_ADDR, 0x0FU, 0x96U);
    (void)i2c_bus_write_byte(DPS368_ADDR, 0x62U, 0x02U);
    (void)i2c_bus_write_byte(DPS368_ADDR, 0x0EU, 0x00U);
    (void)i2c_bus_write_byte(DPS368_ADDR, 0x0FU, 0x00U);

    s_dps_ok = true;
    return true;
}

static bool dps_measure(uint8_t mode, uint8_t ready_mask, uint8_t reg, int32_t *raw)
{
    uint8_t st = 0U, b[3];
    if (!i2c_bus_write_byte(DPS368_ADDR, DPS_MEAS_CFG, mode)) {
        return false;
    }
    for (uint32_t i = 0U; i < 40U; i++) {
        vTaskDelay(pdMS_TO_TICKS(5));
        if (!i2c_bus_read_byte(DPS368_ADDR, DPS_MEAS_CFG, &st)) {
            return false;
        }
        if (0U != (st & ready_mask)) {
            break;
        }
    }
    if (0U == (st & ready_mask)) {
        return false;
    }
    if (!i2c_bus_read_reg(DPS368_ADDR, reg, b, 3U)) {
        return false;
    }
    *raw = twos(((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2], 24);
    return true;
}

bool dps368_read(float *pressure_hpa, float *temp_c)
{
    int32_t rt, rp;
    if (!s_dps_ok ||
        !dps_measure(0x02U, 0x20U, DPS_TMP_B2, &rt) ||
        !dps_measure(0x01U, 0x10U, DPS_PSR_B2, &rp)) {
        return false;
    }
    float t = (float)rt / DPS_KT_8X;
    float p = (float)rp / DPS_KT_8X;
    *temp_c = ((float)s_dps.c0 * 0.5f) + ((float)s_dps.c1 * t);
    float pa = (float)s_dps.c00
             + p * ((float)s_dps.c10 + p * ((float)s_dps.c20 + p * (float)s_dps.c30))
             + t * ((float)s_dps.c01 + p * ((float)s_dps.c11 + p * (float)s_dps.c21));
    *pressure_hpa = pa / 100.0f;
    return true;
}

/*============================================================================*
 * SHT40
 *============================================================================*/
static bool s_sht_ok;

static uint8_t sht_crc(const uint8_t *d, uint32_t n)
{
    uint8_t crc = 0xFFU;
    for (uint32_t i = 0U; i < n; i++) {
        crc ^= d[i];
        for (uint32_t b = 0U; b < 8U; b++) {
            crc = ((crc & 0x80U) != 0U) ? (uint8_t)((crc << 1) ^ 0x31U) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

bool sht40_init(void)
{
    uint8_t cmd = 0x94U;                        /* soft reset */
    if (!i2c_bus_write_raw(SHT40_ADDR, &cmd, 1U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(2));
    s_sht_ok = true;
    return true;
}

bool sht40_read(float *temp_c, float *rh_pct)
{
    uint8_t cmd = 0xFDU, d[6];                  /* high precision */
    if (!s_sht_ok || !i2c_bus_write_raw(SHT40_ADDR, &cmd, 1U)) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    if (!i2c_bus_read_raw(SHT40_ADDR, d, 6U) ||
        (sht_crc(&d[0], 2U) != d[2]) || (sht_crc(&d[3], 2U) != d[5])) {
        return false;
    }
    uint16_t rt = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    uint16_t rh = (uint16_t)(((uint16_t)d[3] << 8) | d[4]);
    float h = -6.0f + 125.0f * ((float)rh / 65535.0f);
    *temp_c = -45.0f + 175.0f * ((float)rt / 65535.0f);
    *rh_pct = (h < 0.0f) ? 0.0f : ((h > 100.0f) ? 100.0f : h);
    return true;
}
