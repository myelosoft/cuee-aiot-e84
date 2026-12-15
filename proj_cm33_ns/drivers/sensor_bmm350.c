/*******************************************************************************
 * sensor_bmm350.c — BMM350 magnetometer on the I3C controller (P3.0/P3.1)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * The BSP brings the I3C block up in PURE mode. The BMM350 answers as an I2C
 * legacy target, so its static address (0x15) is promoted to a dynamic
 * address with SETAASA and every access then runs as I3C SDR. A soft reset
 * drops the part back to I2C mode, so SETAASA is issued again after it.
 * Every read returns two dummy bytes before register data (Bosch SensorAPI).
 *
 * Bring-up order (OTP dump, OTP power-off before any PMU command, BR + FGR
 * magnetic reset) follows the Bosch BMM350 SensorAPI; the I3C sequence and
 * timings were proven on this board by the TESAIoT SDK driver (Apache-2.0).
 ******************************************************************************/
#include "sensors.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cybsp.h"
#include "cy_i3c.h"
#include "cy_sysint.h"
#include "FreeRTOS.h"
#include "task.h"

#define REG_CHIP_ID          (0x00U)
#define REG_PMU_CMD_AGGR_SET (0x04U)
#define REG_PMU_CMD_AXIS_EN  (0x05U)
#define REG_PMU_CMD          (0x06U)
#define REG_MAG_X_XLSB       (0x31U)
#define REG_OTP_CMD          (0x50U)
#define REG_OTP_DATA_MSB     (0x52U)
#define REG_OTP_DATA_LSB     (0x53U)
#define REG_OTP_STATUS       (0x55U)
#define REG_CMD              (0x7EU)

#define CHIP_ID_VAL          (0x33U)
#define PMU_NORMAL           (0x01U)
#define PMU_UPD_OAE          (0x02U)
#define PMU_FGR              (0x05U)
#define PMU_BR               (0x07U)
#define ODR_25HZ             (0x06U)
#define AVG_4                (0x02U)
#define OTP_DIR_READ         (0x20U)
#define OTP_PWR_OFF          (0x80U)
#define DUMMY_BYTES          (2U)

/* Nominal sensitivities without per-part OTP compensation (Bosch API).
 * Good enough for a heading; absolute field strength is approximate. */
#define SENS_XY              (14.55f)
#define SENS_Z               (9.0f)

#define XFER_TIMEOUT_US      (50000UL)

/* Do NOT use CY_I3C_CONTROLLER_ERR_EVENT: the PDL ORs the status code
 * CY_I3C_CONTROLLER_ERROR_CE0 (...|6U) into it, which sets bit 0x2, the same
 * bit as CY_I3C_CONTROLLER_RD_CMPLT_EVENT, so every good read looks failed. */
#define XFER_ERR_EVENTS      (CY_I3C_CONTROLLER_WR_EARLY_TERMINATION_EVENT | \
                              CY_I3C_CRC_ERROR_EVENT | CY_I3C_PARITY_ERROR_EVENT | \
                              CY_I3C_FRAME_ERROR_EVENT | CY_I3C_BROADCAST_ADDR_NACK_ERROR_EVENT | \
                              CY_I3C_ADDR_NACK_ERROR_EVENT | CY_I3C_BUFFER_OVERFLOW_ERROR_EVENT | \
                              CY_I3C_XFER_ABORTED_ERROR_EVENT | CY_I3C_I2C_TGT_WDATA_NACK_ERROR_EVENT | \
                              CY_I3C_CONTROLLER_ERROR_CE0_EVENT | CY_I3C_PEC_ERROR_EVENT)

#define BMM_LOG(...)         printf("[BMM350] " __VA_ARGS__)

static cy_stc_i3c_context_t s_ctx;
static volatile bool        s_done;
static volatile uint32_t    s_events;
static bool                 s_ok;
static uint32_t             s_last_ev;      /* events of the last failed transfer */
static uint32_t             s_last_st;      /* PDL status of the last failed call */

static void i3c_isr(void)
{
    Cy_I3C_Interrupt(CYBSP_I3C_CONTROLLER_HW, &s_ctx);
}

static void i3c_event(uint32_t events)
{
    s_events = events;
    s_done   = true;
}

static bool wait_xfer(void)
{
    for (uint32_t i = 0U; i < XFER_TIMEOUT_US; i++) {
        if (s_done) {
            bool ok = (0U != (s_events & (CY_I3C_CONTROLLER_WR_CMPLT_EVENT |
                                          CY_I3C_CONTROLLER_RD_CMPLT_EVENT))) &&
                      (0U == (s_events & XFER_ERR_EVENTS));
            if (!ok) {
                s_last_ev = s_events;
            }
            return ok;
        }
        Cy_SysLib_DelayUs(1U);
    }
    s_last_ev = 0xFFFFFFFFUL;                       /* timeout: no event */
    return false;
}

static void wait_bus_idle(void)
{
    for (uint32_t w = 0U; w < 500U; w++) {
        if (0U == (CYBSP_I3C_CONTROLLER_HW->PRESENT_STATE & 0x00030000UL)) {
            break;
        }
        Cy_SysLib_DelayUs(100U);
    }
}

static bool setaasa(void)
{
    cy_stc_i3c_device_t dev;
    memset(&dev, 0, sizeof(dev));
    dev.staticAddress = BMM350_ADDR;
    cy_en_i3c_status_t st = Cy_I3C_SetAASA(CYBSP_I3C_CONTROLLER_HW, &dev, 1U, &s_ctx);
    if (CY_I3C_SUCCESS != st) {
        BMM_LOG("SETAASA failed: 0x%08lX\r\n", (unsigned long)st);
        return false;
    }
    wait_bus_idle();
    return true;
}

static bool i3c_bus_init(void)
{
    static bool s_inited;

    NVIC_DisableIRQ(CYBSP_I3C_CONTROLLER_IRQ);
    /* Peripheral group clock first: touching I3C registers without it faults. */
    Cy_SysClk_PeriGroupSlaveInit(CY_MMIO_I3C_PERI_NR, CY_MMIO_I3C_GROUP_NR,
                                 CY_MMIO_I3C_SLAVE_NR, CY_MMIO_I3C_CLK_HF_NR);
    if (s_inited) {
        Cy_I3C_Disable(CYBSP_I3C_CONTROLLER_HW, &s_ctx);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_inited = true;

    Cy_SysClk_PeriphAssignDivider(PCLK_I3C_CLOCK_I3C_EN, CY_SYSCLK_DIV_8_BIT, 0U);
    Cy_SysClk_PeriPclkDisableDivider((en_clk_dst_t)CYBSP_I3C_CONTROLLER_CLK_DIV_GRP_NUM,
                                     CY_SYSCLK_DIV_8_BIT, 0U);
    Cy_SysClk_PeriPclkSetDivider((en_clk_dst_t)CYBSP_I3C_CONTROLLER_CLK_DIV_GRP_NUM,
                                 CY_SYSCLK_DIV_8_BIT, 0U, 7U);
    Cy_SysClk_PeriPclkEnableDivider((en_clk_dst_t)CYBSP_I3C_CONTROLLER_CLK_DIV_GRP_NUM,
                                    CY_SYSCLK_DIV_8_BIT, 0U);

    (void)Cy_GPIO_Pin_Init(CYBSP_I3C_SCL_PORT, CYBSP_I3C_SCL_PIN, &CYBSP_I3C_SCL_config);
    (void)Cy_GPIO_Pin_Init(CYBSP_I3C_SDA_PORT, CYBSP_I3C_SDA_PIN, &CYBSP_I3C_SDA_config);
    Cy_SysLib_DelayUs(100U);

    cy_en_i3c_status_t st = Cy_I3C_Init(CYBSP_I3C_CONTROLLER_HW,
                                        &CYBSP_I3C_CONTROLLER_config, &s_ctx);
    if (CY_I3C_SUCCESS != st) {
        BMM_LOG("I3C init failed: 0x%08lX\r\n", (unsigned long)st);
        return false;
    }
    Cy_I3C_Enable(CYBSP_I3C_CONTROLLER_HW, &s_ctx);
    vTaskDelay(pdMS_TO_TICKS(50));

    /* No interrupt yet: SETAASA runs polled, an ISR here storms. */
    if (!setaasa()) {
        return false;
    }

    Cy_I3C_RegisterEventCallback(CYBSP_I3C_CONTROLLER_HW, i3c_event, &s_ctx);
    const cy_stc_sysint_t irq = { .intrSrc = CYBSP_I3C_CONTROLLER_IRQ, .intrPriority = 3U };
    (void)Cy_SysInt_Init(&irq, i3c_isr);
    NVIC_ClearPendingIRQ(CYBSP_I3C_CONTROLLER_IRQ);
    NVIC_EnableIRQ(CYBSP_I3C_CONTROLLER_IRQ);
    return true;
}

static bool wr(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    cy_stc_i3c_controller_xfer_config_t x = {
        .targetAddress = BMM350_ADDR, .buffer = buf, .bufferSize = 2U, .toc = true
    };
    s_done = false;
    s_events = 0U;
    s_last_st = (uint32_t)Cy_I3C_ControllerWrite(CYBSP_I3C_CONTROLLER_HW, &x, &s_ctx);
    if (CY_I3C_SUCCESS != s_last_st) {
        return false;
    }
    bool ok = wait_xfer();
    Cy_SysLib_DelayUs(500U);
    return ok;
}

static bool rd(uint8_t reg, uint8_t *data, uint8_t len)
{
    uint8_t tmp[16];
    uint32_t total = (uint32_t)len + DUMMY_BYTES;
    if (total > sizeof(tmp)) {
        return false;
    }
    cy_stc_i3c_controller_xfer_config_t w = {
        .targetAddress = BMM350_ADDR, .buffer = &reg, .bufferSize = 1U, .toc = true
    };
    s_done = false;
    s_events = 0U;
    s_last_st = (uint32_t)Cy_I3C_ControllerWrite(CYBSP_I3C_CONTROLLER_HW, &w, &s_ctx);
    if ((CY_I3C_SUCCESS != s_last_st) || !wait_xfer()) {
        return false;
    }
    Cy_SysLib_DelayUs(500U);

    cy_stc_i3c_controller_xfer_config_t r = {
        .targetAddress = BMM350_ADDR, .buffer = tmp, .bufferSize = total, .toc = true
    };
    s_done = false;
    s_events = 0U;
    s_last_st = (uint32_t)Cy_I3C_ControllerRead(CYBSP_I3C_CONTROLLER_HW, &r, &s_ctx);
    if ((CY_I3C_SUCCESS != s_last_st) || !wait_xfer()) {
        return false;
    }
    memcpy(data, &tmp[DUMMY_BYTES], len);
    return true;
}

static bool otp_dump_and_power_off(void)
{
    for (uint8_t i = 0U; i < 32U; i++) {
        uint8_t st = 0U, msb, lsb;
        if (!wr(REG_OTP_CMD, (uint8_t)(OTP_DIR_READ | (i & 0x1FU)))) {
            return false;
        }
        for (uint32_t p = 0U; p < 20U; p++) {
            Cy_SysLib_DelayUs(300U);
            (void)rd(REG_OTP_STATUS, &st, 1U);
            if ((0U != (st & 0xE0U)) || (0U != (st & 0x01U))) {
                break;
            }
        }
        if (0U != (st & 0xE0U)) {
            return false;
        }
        (void)rd(REG_OTP_DATA_MSB, &msb, 1U);
        (void)rd(REG_OTP_DATA_LSB, &lsb, 1U);
    }
    /* Power the OTP down before any PMU command or the PMU rejects it. */
    return wr(REG_OTP_CMD, OTP_PWR_OFF);
}

bool bmm350_init(void)
{
    uint8_t id = 0U;

    s_ok = false;
    s_last_ev = 0U;
    s_last_st = 0U;
    if (!i3c_bus_init()) {
        BMM_LOG("FAIL: I3C bus init\r\n");
        return false;
    }
    (void)wr(REG_CMD, 0xB6U);                       /* soft reset */
    vTaskDelay(pdMS_TO_TICKS(24));
    if (!setaasa()) {                                /* back to I3C after reset */
        BMM_LOG("FAIL: re-SETAASA after soft reset\r\n");
        return false;
    }
    bool rd_ok = false;
    for (uint32_t r = 0U; (r < 5U) && (CHIP_ID_VAL != id); r++) {
        rd_ok = rd(REG_CHIP_ID, &id, 1U);
        if (CHIP_ID_VAL != id) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    if (CHIP_ID_VAL != id) {
        BMM_LOG("FAIL: chip ID=0x%02X (want 0x%02X) rd=%d st=0x%08lX ev=0x%08lX\r\n",
                id, CHIP_ID_VAL, rd_ok ? 1 : 0,
                (unsigned long)s_last_st, (unsigned long)s_last_ev);
        return false;
    }
    if (!otp_dump_and_power_off()) {
        BMM_LOG("FAIL: OTP dump st=0x%08lX ev=0x%08lX\r\n",
                (unsigned long)s_last_st, (unsigned long)s_last_ev);
        return false;
    }
    (void)wr(REG_PMU_CMD, PMU_BR);                  /* bit reset          */
    vTaskDelay(pdMS_TO_TICKS(14));
    (void)wr(REG_PMU_CMD, PMU_FGR);                 /* flux-guide reset   */
    vTaskDelay(pdMS_TO_TICKS(18));
    (void)wr(REG_PMU_CMD_AGGR_SET, (uint8_t)((AVG_4 << 4) | ODR_25HZ));
    (void)wr(REG_PMU_CMD, PMU_UPD_OAE);
    vTaskDelay(pdMS_TO_TICKS(1));
    (void)wr(REG_PMU_CMD_AXIS_EN, 0x07U);           /* X, Y, Z            */
    (void)wr(REG_PMU_CMD, PMU_NORMAL);
    vTaskDelay(pdMS_TO_TICKS(38));
    s_ok = true;
    BMM_LOG("ready (chip ID 0x%02X, 25 Hz, avg 4)\r\n", id);
    return true;
}

bool bmm350_read(float mag_ut[3])
{
    uint8_t d[9];
    if (!s_ok || !rd(REG_MAG_X_XLSB, d, sizeof(d))) {
        return false;
    }
    for (uint32_t i = 0U; i < 3U; i++) {
        int32_t raw = (int32_t)((uint32_t)((int32_t)(int8_t)d[3U * i + 2U]) << 16) |
                      ((int32_t)d[3U * i + 1U] << 8) | (int32_t)d[3U * i];
        mag_ut[i] = (float)raw / ((2U == i) ? SENS_Z : SENS_XY);
    }
    return true;
}

/*============================================================================*
 * Compass: hard-iron auto calibration + circular mean of the last N headings
 *============================================================================*/
#define CAL_MIN_SPREAD_UT   (15.0f)   /* about half a turn at mid latitudes  */
#define CAL_MIN_SAMPLES     (50U)
#define HEADING_AVG_N       (8U)

static float    s_min[2], s_max[2], s_off[2];
static uint32_t s_cal_n;
static bool     s_cal_ok;
static float    s_hs[HEADING_AVG_N], s_hc[HEADING_AVG_N];
static uint32_t s_h_idx, s_h_cnt;

void compass_reset(void)
{
    s_min[0] = s_min[1] = 1e9f;
    s_max[0] = s_max[1] = -1e9f;
    s_off[0] = s_off[1] = 0.0f;
    s_cal_n = 0U;
    s_cal_ok = false;
    s_h_idx = s_h_cnt = 0U;
}

float compass_heading(const float mag_ut[3], bool *cal_valid)
{
    /* compass_reset() must have run once (sensor_hub does it at start). */
    for (uint32_t i = 0U; i < 2U; i++) {
        if (mag_ut[i] < s_min[i]) { s_min[i] = mag_ut[i]; }
        if (mag_ut[i] > s_max[i]) { s_max[i] = mag_ut[i]; }
    }
    s_cal_n++;
    if ((s_cal_n >= CAL_MIN_SAMPLES) &&
        ((s_max[0] - s_min[0]) > CAL_MIN_SPREAD_UT) &&
        ((s_max[1] - s_min[1]) > CAL_MIN_SPREAD_UT)) {
        s_off[0] = 0.5f * (s_max[0] + s_min[0]);
        s_off[1] = 0.5f * (s_max[1] + s_min[1]);
        s_cal_ok = true;
    }

    float x = mag_ut[0] - (s_cal_ok ? s_off[0] : 0.0f);
    float y = mag_ut[1] - (s_cal_ok ? s_off[1] : 0.0f);
    float a = atan2f(x, y);                          /* 0 = +Y (north) */

    s_hs[s_h_idx] = sinf(a);
    s_hc[s_h_idx] = cosf(a);
    s_h_idx = (s_h_idx + 1U) % HEADING_AVG_N;
    if (s_h_cnt < HEADING_AVG_N) {
        s_h_cnt++;
    }
    float ss = 0.0f, cc = 0.0f;
    for (uint32_t i = 0U; i < s_h_cnt; i++) {
        ss += s_hs[i];
        cc += s_hc[i];
    }
    float deg = atan2f(ss, cc) * (180.0f / 3.14159265f);
    if (deg < 0.0f) {
        deg += 360.0f;
    }
    if (NULL != cal_valid) {
        *cal_valid = s_cal_ok;
    }
    return deg;
}
