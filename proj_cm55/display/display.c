/*******************************************************************************
 * display.c — panel bring-up and LVGL 9 port (software rendering)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sequence after Infineon's mtb-example-psoc-edge-gfx-lvgl-demo:
 *   GFXSS init -> DC interrupt -> SCB5 I2C -> panel MCU init -> LVGL ->
 *   display driver (2 full frame buffers, DIRECT mode) -> FT5406 touch.
 *
 * Board notes (TESAIoT field experience):
 *   - A warm reset can leave a target holding SDA low on SCB5; the bus is
 *     clocked free before the SCB takes the pins.
 *   - The backlight needs a cold 0->1 power edge: after `make program`, unplug
 *     USB, wait ~10 s, plug back in, or the screen stays dark.
 ******************************************************************************/
#include "display.h"

#include <string.h>
#include "cybsp.h"
#include "cy_sysint.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lvgl.h"
#include "mtb_disp_dsi_waveshare_4p3.h"
#include "mtb_ctp_ft5406.h"

#include "gfxss_config.h"

#define DC_IRQ_PRIORITY       (3U)
#define I2C_IRQ_PRIORITY      (2U)
#define BYTES_PER_PIXEL       (2U)                      /* RGB565 */
#define FB_SIZE               (DISP_BUF_HOR_RES * DISP_VER_RES * BYTES_PER_PIXEL)

/* Both frame buffers live in the GFX region of SOCMEM (linker: .cy_gpu_buf). */
CY_SECTION(".cy_gpu_buf") CY_ALIGN(64) static uint8_t s_fb0[FB_SIZE];
CY_SECTION(".cy_gpu_buf") CY_ALIGN(64) static uint8_t s_fb1[FB_SIZE];

cy_stc_scb_i2c_context_t     g_i2c3v3_ctx;
static cy_stc_gfx_context_t  s_gfx_ctx;
static TaskHandle_t          s_gfx_task;
static bool                  s_ok;

static mtb_ctp_ft5406_config_t s_touch_cfg = {
    .i2c_base    = I2C3V3_HW,
    .i2c_context = &g_i2c3v3_ctx,
};
static bool              s_touch_ok;
static volatile uint16_t s_tx, s_ty;
static volatile bool     s_tdown;

/*----------------------------------------------------------------------------*/
static void dc_isr(void)
{
    BaseType_t woken = pdFALSE;
    Cy_GFXSS_Clear_DC_Interrupt(GFXSS, &s_gfx_ctx);
    if (NULL != s_gfx_task) {
        vTaskNotifyGiveFromISR(s_gfx_task, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

static void i2c_isr(void)
{
    Cy_SCB_I2C_Interrupt(I2C3V3_HW, &g_i2c3v3_ctx);
}

/* Nine SCL pulses and a STOP release a target still driving SDA. */
static void i2c3v3_bus_clear(void)
{
    GPIO_PRT_Type *scl_p = CYBSP_I2C_SCL_3V3_PORT;
    GPIO_PRT_Type *sda_p = CYBSP_I2C_SDA_3V3_PORT;
    const uint32_t scl = CYBSP_I2C_SCL_3V3_PIN;
    const uint32_t sda = CYBSP_I2C_SDA_3V3_PIN;
    en_hsiom_sel_t hs_scl = Cy_GPIO_GetHSIOM(scl_p, scl);
    en_hsiom_sel_t hs_sda = Cy_GPIO_GetHSIOM(sda_p, sda);
    uint32_t dm_scl = Cy_GPIO_GetDrivemode(scl_p, scl);
    uint32_t dm_sda = Cy_GPIO_GetDrivemode(sda_p, sda);

    Cy_GPIO_Write(scl_p, scl, 1U);
    Cy_GPIO_Write(sda_p, sda, 1U);
    Cy_GPIO_SetDrivemode(scl_p, scl, CY_GPIO_DM_OD_DRIVESLOW);
    Cy_GPIO_SetDrivemode(sda_p, sda, CY_GPIO_DM_OD_DRIVESLOW);
    Cy_GPIO_SetHSIOM(scl_p, scl, HSIOM_SEL_GPIO);
    Cy_GPIO_SetHSIOM(sda_p, sda, HSIOM_SEL_GPIO);
    Cy_SysLib_DelayUs(10U);
    for (uint32_t i = 0U; (i < 9U) && (0U == Cy_GPIO_Read(sda_p, sda)); i++) {
        Cy_GPIO_Write(scl_p, scl, 0U); Cy_SysLib_DelayUs(5U);
        Cy_GPIO_Write(scl_p, scl, 1U); Cy_SysLib_DelayUs(5U);
    }
    Cy_GPIO_Write(scl_p, scl, 0U); Cy_SysLib_DelayUs(5U);
    Cy_GPIO_Write(sda_p, sda, 0U); Cy_SysLib_DelayUs(5U);
    Cy_GPIO_Write(scl_p, scl, 1U); Cy_SysLib_DelayUs(5U);
    Cy_GPIO_Write(sda_p, sda, 1U); Cy_SysLib_DelayUs(10U);

    Cy_GPIO_SetHSIOM(scl_p, scl, hs_scl);
    Cy_GPIO_SetHSIOM(sda_p, sda, hs_sda);
    Cy_GPIO_SetDrivemode(scl_p, scl, dm_scl);
    Cy_GPIO_SetDrivemode(sda_p, sda, dm_sda);
}

bool display_bus_init(void)
{
    static bool s_bus_ok;
    if (s_bus_ok) {
        return true;
    }
    i2c3v3_bus_clear();
    if (CY_SCB_I2C_SUCCESS != Cy_SCB_I2C_Init(I2C3V3_HW, &CYBSP_I2C_DISPLAY_CONTROLLER_config,
                                              &g_i2c3v3_ctx)) {
        return false;
    }
    const cy_stc_sysint_t irq = {
        .intrSrc = CYBSP_I2C_DISPLAY_CONTROLLER_IRQ, .intrPriority = I2C_IRQ_PRIORITY
    };
    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&irq, i2c_isr)) {
        return false;
    }
    NVIC_EnableIRQ(CYBSP_I2C_DISPLAY_CONTROLLER_IRQ);
    Cy_SCB_I2C_Enable(I2C3V3_HW);
    s_bus_ok = true;
    return true;
}

/*----------------------------------------------------------------------------*/
static void disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)area;
    /* DIRECT mode: called once per dirty area; swap only on the last one. */
    if (lv_display_flush_is_last(disp)) {
        (void)ulTaskNotifyTake(pdTRUE, 0);                  /* drop stale vsync */
        (void)Cy_GFXSS_Set_FrameBuffer(GFXSS, (uint32_t *)px_map, &s_gfx_ctx);
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100)); /* wait for scan-out */
    }
    lv_display_flush_ready(disp);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    int x = 0, y = 0;
    mtb_ctp_touch_event_t ev = MTB_CTP_TOUCH_UP;
    bool down = false;

    if (s_touch_ok &&
        (CY_SCB_I2C_SUCCESS == mtb_ctp_ft5406_get_single_touch(&ev, &x, &y)) &&
        ((MTB_CTP_TOUCH_DOWN == ev) || (MTB_CTP_TOUCH_CONTACT == ev))) {
        /* The panel is mounted rotated 180 degrees relative to the touch IC. */
        x = (int)DISP_HOR_RES - x;
        y = (int)DISP_VER_RES - y;
        if (x < 0) { x = 0; }
        if (y < 0) { y = 0; }
        s_tx = (uint16_t)x;
        s_ty = (uint16_t)y;
        down = true;
    }
    s_tdown = down;
    data->point.x = (int32_t)s_tx;
    data->point.y = (int32_t)s_ty;
    data->state   = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick_cb(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/*----------------------------------------------------------------------------*/
bool display_init(void)
{
    s_gfx_task = xTaskGetCurrentTaskHandle();

    gfx_config.mipi_dsi_cfg              = &mtb_disp_waveshare_4p3_dsi_config;
    gfx_graphics_layer.buffer_address    = (gctADDRESS *)s_fb0;
    gfx_graphics_layer.uv_buffer_address = (gctADDRESS *)s_fb0;
    memset(s_fb0, 0, sizeof(s_fb0));
    memset(s_fb1, 0, sizeof(s_fb1));

    if (CY_GFX_SUCCESS != Cy_GFXSS_Init(GFXSS, &gfx_config, &s_gfx_ctx)) {
        return false;
    }
    const cy_stc_sysint_t dc_irq = { .intrSrc = GFXSS_DC_IRQ, .intrPriority = DC_IRQ_PRIORITY };
    if (CY_SYSINT_SUCCESS != Cy_SysInt_Init(&dc_irq, dc_isr)) {
        return false;
    }
    NVIC_EnableIRQ(GFXSS_DC_IRQ);

    if (!display_bus_init()) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(500));                     /* panel MCU boot */
    if (CY_SCB_I2C_SUCCESS != mtb_disp_waveshare_4p3_init(I2C3V3_HW, &g_i2c3v3_ctx)) {
        return false;
    }

    lv_init();
    lv_tick_set_cb(tick_cb);

    lv_display_t *disp = lv_display_create(DISP_BUF_HOR_RES, DISP_VER_RES);
    lv_display_set_flush_cb(disp, disp_flush);
    /* Explicit stride: the buffer is 832 px wide, the visible area 800 px. */
    lv_display_set_buffers_with_stride(disp, s_fb0, s_fb1, sizeof(s_fb0),
                                       DISP_BUF_HOR_RES * BYTES_PER_PIXEL,
                                       LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_resolution(disp, DISP_HOR_RES, DISP_VER_RES);
    Cy_GFXSS_Clear_DC_Interrupt(GFXSS, &s_gfx_ctx);

    s_touch_ok = (CY_SCB_I2C_SUCCESS == mtb_ctp_ft5406_init(&s_touch_cfg));
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);

    s_ok = true;
    return true;
}

bool display_ok(void)
{
    return s_ok;
}

bool display_touch(uint16_t *x, uint16_t *y)
{
    *x = s_tx;
    *y = s_ty;
    return s_tdown;
}
