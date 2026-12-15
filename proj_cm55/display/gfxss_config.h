/* gfxss_config.h — GFXSS structures for the Waveshare 4.3" DSI panel */
#ifndef GFXSS_CONFIG_H
#define GFXSS_CONFIG_H

#include "cy_graphics.h"

#define DISP_HOR_RES        (800U)   /* visible width                       */
#define DISP_VER_RES        (480U)
#define DISP_BUF_HOR_RES    (832U)   /* scan-out width (16-px aligned)      */

#define GFXSS_DC_IRQ        (gfxss_interrupt_dc_IRQn)

extern cy_stc_gfx_layer_config_t gfx_graphics_layer;
extern cy_stc_gfx_config_t       gfx_config;

#endif /* GFXSS_CONFIG_H */
