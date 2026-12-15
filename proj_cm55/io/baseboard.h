/*******************************************************************************
 * baseboard.h — QWA309 devices on the 3.3 V header I2C (CM55, GFX task only)
 *
 *   0x08  CapSense controller (PSoC 4000T): BTN0, BTN1, slider, and SW1-SW4
 *         when its firmware speaks snapshot protocol 0x0D / 0x0E.
 *         Needs base-board switch SW12 ON (joins it to P17.0/P17.1).
 *   0x10  DFRobot DFR0522 16x8 RGB LED matrix (5 V via SW11).
 ******************************************************************************/
#ifndef BASEBOARD_H
#define BASEBOARD_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool    answered;      /* controller found at start-up            */
    bool    live;          /* last read succeeded                     */
    uint8_t proto;         /* 0 legacy, 0x0D / 0x0E snapshot          */
    uint8_t btn0, btn1;
    uint8_t slider;        /* 0..100 (0 while untouched)              */
    bool    slider_touched;
    uint8_t switches;      /* bit0..3 = SW1..SW4 (snapshot only)      */
} capsense_state_t;

void capsense_probe(void);
void capsense_poll(void);                  /* call every ~50 ms */
const capsense_state_t *capsense_get(void);

#define RGB_W   (16U)
#define RGB_H   (8U)

bool rgb_probe(void);
bool rgb_present(void);
bool rgb_clear(void);
bool rgb_fill(uint8_t color);
bool rgb_pixel(uint8_t x, uint8_t y, uint8_t color);
/* Paint a whole 16x8 frame (one color byte per pixel, row-major); only the
 * pixels that differ from what the panel shows are sent. */
bool rgb_frame(const uint8_t frame[RGB_W * RGB_H]);

#endif /* BASEBOARD_H */
