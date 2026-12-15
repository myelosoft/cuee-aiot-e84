/*******************************************************************************
 * app_core.h — CM55 application glue (GFX task only)
 *
 *   - executes commands from CM33 (RGB matrix, LCD page, toast)
 *   - polls CapSense, animates the RGB matrix
 *   - publishes CM55 sensor data to shared memory (shm.s55)
 *   - offers the UI a way to send commands to CM33
 *
 * app_core_tick() is driven every 50 ms: by an LVGL timer when the display
 * is up, or by a plain loop when it is not (headless mode keeps the radar,
 * microphone, CapSense and RGB matrix reachable from the web page).
 ******************************************************************************/
#ifndef APP_CORE_H
#define APP_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include "app_shared.h"

#define APP_CORE_TICK_MS   (50U)

typedef struct {
    void (*on_page)(uint8_t page);
    void (*on_toast)(const char *text);
} app_core_ui_hooks_t;

void    app_core_init(const app_core_ui_hooks_t *hooks);
void    app_core_tick(void);

uint8_t app_core_rgb_mode(void);
void    app_core_set_rgb_mode(uint8_t mode);
void    app_core_rgb_fill(uint8_t color);
void    app_core_set_page_reported(uint8_t page);

bool    app_core_to_cm33(uint16_t id, uint16_t arg0, int32_t arg1);
bool    app_core_wifi_join(const char *ssid, const char *password);

/* Latest copies of CM33-owned blocks (refreshed every tick) */
const shm_cm33_sensors_t *app_core_s33(void);
const shm_net_t          *app_core_net(void);
const shm_wifi_scan_t    *app_core_scan(void);
const shm_cm55_sensors_t *app_core_s55(void);
const shm_mqtt_t         *app_core_mqtt(void);
bool                      app_core_cm33_alive(void);

/* ui.c reports its frame rate here (published in shm.s55.ui_fps) */
void                      app_core_set_fps(uint32_t fps);

#endif /* APP_CORE_H */
