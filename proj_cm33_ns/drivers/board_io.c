/*******************************************************************************
 * board_io.c — LEDs, buttons, potentiometers (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/
#include "board_io.h"

#include "cybsp.h"
#include "cy_autanalog.h"

/* Push buttons on the QWA309 base board (pin numbers printed beside them) */
#define SW5_PORT        (GPIO_PRT17)
#define SW5_PIN         (7U)
#define SW6_PORT        (GPIO_PRT17)
#define SW6_PIN         (5U)

/* Printed VR1..VR4 -> SAR GPIO channel. VR1/VR2 are swapped against the
 * schematic designators; the printed labels win (TESAIoT J7 chapter). */
static const uint8_t s_pot_ch[BOARD_POT_COUNT] = { 5U, 4U, 6U, 7U };
#define POT_SAR_IDX     (0U)
#define POT_READY_MASK  ((uint8_t)(CY_AUTANALOG_SAR_CHAN_MASK_GPIO4 | \
                                   CY_AUTANALOG_SAR_CHAN_MASK_GPIO5 | \
                                   CY_AUTANALOG_SAR_CHAN_MASK_GPIO6 | \
                                   CY_AUTANALOG_SAR_CHAN_MASK_GPIO7))

static bool s_led[BOARD_LED_COUNT];
static bool s_pots_started;
static volatile bool s_cam_power;
static volatile bool s_rs485;          /* P17.5/P17.7 drive the RS-485 transceiver */

static GPIO_PRT_Type *led_port(uint32_t i)
{
    return (0U == i) ? CYBSP_USER_LED1_PORT : CYBSP_USER_LED2_PORT;
}

static uint32_t led_pin(uint32_t i)
{
    return (0U == i) ? CYBSP_USER_LED1_PIN : CYBSP_USER_LED2_PIN;
}

void board_io_init(void)
{
    /* P17.5 first: see the hazard note in board_io.h. */
    Cy_GPIO_Pin_FastInit(SW6_PORT, SW6_PIN, CY_GPIO_DM_PULLUP, 1U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(SW5_PORT, SW5_PIN, CY_GPIO_DM_PULLUP, 1U, HSIOM_SEL_GPIO);
    Cy_GPIO_Pin_FastInit(CYBSP_USER_BTN_PORT, CYBSP_USER_BTN_PIN, CY_GPIO_DM_PULLUP, 1U,
                         HSIOM_SEL_GPIO);

    for (uint32_t i = 0U; i < BOARD_LED_COUNT; i++) {
        Cy_GPIO_Pin_FastInit(led_port(i), led_pin(i), CY_GPIO_DM_STRONG_IN_OFF,
                             CYBSP_LED_STATE_OFF, HSIOM_SEL_GPIO);
        s_led[i] = false;
    }
}

bool board_pots_init(void)
{
    /* design.modus carries the AutAnalog config, but init_cycfg_peripherals()
     * does not start it. */
    if (s_pots_started) {
        return true;
    }
    if (CY_AUTANALOG_SUCCESS != Cy_AutAnalog_Init(&autonomous_analog_init)) {
        return false;
    }
    Cy_AutAnalog_SetInterruptMask(CY_AUTANALOG_INT_SAR0_RESULT);
    Cy_AutAnalog_StartAutonomousControl();
    s_pots_started = true;
    return true;
}

void board_led_set(uint32_t idx, bool on)
{
    if (idx >= BOARD_LED_COUNT) {
        return;
    }
    Cy_GPIO_Write(led_port(idx), led_pin(idx), on ? CYBSP_LED_STATE_ON : CYBSP_LED_STATE_OFF);
    s_led[idx] = on;
}

bool board_led_get(uint32_t idx)
{
    return (idx < BOARD_LED_COUNT) ? s_led[idx] : false;
}

void board_led_toggle(uint32_t idx)
{
    board_led_set(idx, !board_led_get(idx));
}

void board_rs485_claim(bool on)
{
    s_rs485 = on;
}

bool board_rs485_claimed(void)
{
    return s_rs485;
}

bool board_btn_sw5(void)
{
    if (s_cam_power || s_rs485) {
        return false;               /* the pin is the camera's PWDN line now */
    }
    return (CYBSP_BTN_PRESSED == Cy_GPIO_Read(SW5_PORT, SW5_PIN));
}

void board_cam_power(bool on)
{
    /* P17.7 is SW5 on the base board and OV7675 PWDN (active high) on the
     * camera connector. Camera on: drive it low; pressing SW5 then only
     * shorts ground to ground. Camera off: back to a pulled-up input, which
     * also holds the sensor in power-down. P17.5 (SW6 / CAM_RESET, active
     * low) stays a pulled-up input in both cases. */
    if (on && s_rs485) {
        return;                     /* RS-485 owns the pins: the camera stays off */
    }
    if (on) {
        Cy_GPIO_Pin_FastInit(SW5_PORT, SW5_PIN, CY_GPIO_DM_STRONG_IN_OFF, 0U, HSIOM_SEL_GPIO);
    } else {
        Cy_GPIO_Pin_FastInit(SW5_PORT, SW5_PIN, CY_GPIO_DM_PULLUP, 1U, HSIOM_SEL_GPIO);
    }
    s_cam_power = on;
}

bool board_cam_power_get(void)
{
    return s_cam_power;
}

bool board_btn_sw6(void)
{
    if (s_rs485) {
        return false;
    }
    return (CYBSP_BTN_PRESSED == Cy_GPIO_Read(SW6_PORT, SW6_PIN));
}

bool board_btn_user(void)
{
    return (CYBSP_BTN_PRESSED == Cy_GPIO_Read(CYBSP_USER_BTN_PORT, CYBSP_USER_BTN_PIN));
}

bool board_pots_read(uint16_t out[BOARD_POT_COUNT])
{
    if (!s_pots_started) {
        return false;
    }
    /* A zero reading proves nothing (an unscanned channel also reads 0), so
     * wait once for the SAR to report a result on all four channels. */
    static bool s_live;
    if (!s_live) {
        if (POT_READY_MASK != (Cy_AutAnalog_SAR_GetHSchanResultStatus(POT_SAR_IDX) & POT_READY_MASK)) {
            return false;
        }
        s_live = true;
    }
    for (uint32_t i = 0U; i < BOARD_POT_COUNT; i++) {
        int32_t v = Cy_AutAnalog_SAR_ReadResult(POT_SAR_IDX, CY_AUTANALOG_SAR_INPUT_GPIO, s_pot_ch[i]);
        if (v < 0) {
            v = 0;
        }
        if (v > (int32_t)POT_FULL_SCALE) {
            v = (int32_t)POT_FULL_SCALE;
        }
        out[i] = (uint16_t)v;
    }
    return true;
}
