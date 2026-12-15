/*******************************************************************************
 * gfxss_config.c — Graphics subsystem configuration for the 4.3" DSI panel
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * The TESAIoT BSP's design.modus does not enable GFXSS, so the structures the
 * Device Configurator would normally generate are written out here. Values
 * follow the TESAIoT SDK gfxss_config.c (Apache-2.0) and Infineon's
 * mtb-example-psoc-edge-gfx-lvgl-demo; the MIPI-DSI timing comes from the
 * display-dsi-waveshare-4-3-lcd library at run time (display.c).
 *
 * The panel is 800x480 but the controller scans an 832-pixel-wide buffer
 * (16-pixel alignment); LVGL draws into the left 800 columns.
 ******************************************************************************/
#include "gfxss_config.h"

cy_stc_gfx_layer_config_t gfx_graphics_layer =
{
    .layer_type        = GFX_LAYER_GRAPHICS,
    .buffer_address    = NULL,                /* set before Cy_GFXSS_Init */
    .uv_buffer_address = NULL,
    .input_format_type = vivRGB565,
    .tiling_type       = vivLINEAR,
    .pos_x             = 0,
    .pos_y             = 0,
    .width             = DISP_BUF_HOR_RES,
    .height            = DISP_VER_RES,
    .zorder            = 0,
    .layer_enable      = true,
    .visibility        = true,
};

static cy_stc_gfx_layer_config_t gfx_overlay0_layer =
{
    .layer_type        = GFX_LAYER_OVERLAY0,
    .buffer_address    = NULL,
    .uv_buffer_address = NULL,
    .input_format_type = vivRGB565,
    .tiling_type       = vivLINEAR,
    .pos_x             = 0,
    .pos_y             = 0,
    .width             = 1,
    .height            = 1,
    .zorder            = 0,
    .layer_enable      = false,
    .visibility        = false,
};

static cy_stc_gfx_layer_config_t gfx_overlay1_layer =
{
    .layer_type        = GFX_LAYER_OVERLAY1,
    .buffer_address    = NULL,
    .uv_buffer_address = NULL,
    .input_format_type = vivRGB565,
    .tiling_type       = vivLINEAR,
    .pos_x             = 0,
    .pos_y             = 0,
    .width             = 1,
    .height            = 1,
    .zorder            = 0,
    .layer_enable      = false,
    .visibility        = false,
};

static cy_stc_gfx_dc_config_t gfx_dc_config =
{
    .gfx_layer_config  = &gfx_graphics_layer,
    .ovl0_layer_config = &gfx_overlay0_layer,
    .ovl1_layer_config = &gfx_overlay1_layer,
    .display_type      = GFX_DISP_TYPE_DSI_DPI,
    .display_format    = vivD24,
    .display_size      = vivDISPLAY_CUSTOMIZED,
    .display_width     = DISP_BUF_HOR_RES,
    .display_height    = DISP_VER_RES,
};

/* The GPU is powered but unused: LVGL renders in software on the CM55
 * (Helium-capable) — simpler, and no VGLite heap. */
static cy_stc_gfx_gpu_cfg_t gfx_gpu_config =
{
    .enable = true,
};

cy_stc_gfx_config_t gfx_config =
{
    .dc_cfg              = &gfx_dc_config,
    .gpu_cfg             = &gfx_gpu_config,
    .mipi_dsi_cfg        = NULL,              /* panel library's config, set at run time */
    .display_update_type = GFX_DOUBLE_BUFFER,
    .clockHz             = 399999999U,
};
