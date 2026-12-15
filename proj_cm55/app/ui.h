/*******************************************************************************
 * ui.h — LVGL touch dashboard on the 4.3" panel (CM55, GFX task)
 *
 * Pages (same order as the web page's "LCD page" buttons):
 *   0 Home    big tiles + QR code of the web dashboard
 *   1 Motion  accelerometer chart, gyro, tilt, compass
 *   2 Env     temperature / humidity / pressure / altitude
 *   3 Board   pots, buttons, CapSense, LEDs, RGB matrix controls
 *   4 Wi-Fi   status, scan, join (on-screen keyboard), SoftAP
 *   5 Vision  camera preview, image classification / object detection (NPU)
 ******************************************************************************/
#ifndef UI_H
#define UI_H

#include <stdint.h>

#define UI_PAGE_COUNT   (6U)
#define UI_PAGE_VISION  (5U)

void ui_create(void);              /* after lv_init() + display driver */
void ui_show_page(uint8_t page);
void ui_toast(const char *text);

#endif /* UI_H */
