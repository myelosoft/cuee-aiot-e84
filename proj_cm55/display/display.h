/*******************************************************************************
 * display.h — 4.3" MIPI-DSI panel + FT5406 touch + LVGL 9 port (CM55)
 *
 * Everything here runs in the GFX task. The 3.3 V header I2C bus (SCB5,
 * P17.0/P17.1) is initialised here and is then used ONLY from the GFX task:
 * touch (LVGL indev), CapSense and the RGB matrix all run from LVGL timers,
 * so the bus never needs a lock.
 ******************************************************************************/
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include "cybsp.h"
#include "cy_scb_i2c.h"

/* SCB5 handle for the other drivers on the bus (GFX task only!) */
#define I2C3V3_HW           (CYBSP_I2C_DISPLAY_CONTROLLER_HW)
extern cy_stc_scb_i2c_context_t g_i2c3v3_ctx;

/* Clear and initialise the 3.3 V header bus (SCB5). Safe to call twice;
 * display_init() calls it too. */
bool display_bus_init(void);

/* Bring up GFXSS, the panel, LVGL and touch. Must run in the GFX task
 * (the flush callback waits for a task notification from the DC ISR). */
bool display_init(void);

/* true once the panel answered and LVGL is running */
bool display_ok(void);

/* last touch, for the shared-memory report */
bool display_touch(uint16_t *x, uint16_t *y);

#endif /* DISPLAY_H */
