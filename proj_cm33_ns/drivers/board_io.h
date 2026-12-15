/*******************************************************************************
 * board_io.h — LEDs, push buttons and potentiometers (CM33_NS)
 *
 *   LED1  P10.7   LED2  P10.5     (SoM, active high)
 *   USER  P7.0    SoM user button (active low)
 *   SW5   P17.7   SW6   P17.5     (QWA309 base board, active low)
 *   VR1..VR4      AutAnalog SAR GPIO ch 5,4,6,7 (P15.5,P15.4,P15.6,P15.7)
 *                 0..4095 = 0..1800 mV (pots sit on the 1.8 V analog rail)
 *
 * P17.5 HAZARD: the BSP drives P17.5 as a strong HIGH output at boot (camera
 * reset / USB-host VBUS enable) and SW6 shorts it to GND with no resistor.
 * board_io_init() re-configures it as an input with pull-up first thing, so
 * call it right after cybsp_init().
 ******************************************************************************/
#ifndef BOARD_IO_H
#define BOARD_IO_H

#include <stdint.h>
#include <stdbool.h>

#define BOARD_LED_COUNT     (2U)
#define BOARD_POT_COUNT     (4U)
#define POT_FULL_SCALE      (4095U)
#define POT_FULL_SCALE_MV   (1800U)

void board_io_init(void);           /* GPIO only — safe before the scheduler */
bool board_pots_init(void);         /* starts the AutAnalog SAR scan          */

void board_led_set(uint32_t idx, bool on);
bool board_led_get(uint32_t idx);
void board_led_toggle(uint32_t idx);

bool board_btn_sw5(void);           /* true while pressed (false while the camera is on) */
bool board_btn_sw6(void);
bool board_btn_user(void);

/* OV7675 camera power through P17.7 (shared with SW5), see board_io.c */
void board_cam_power(bool on);
bool board_cam_power_get(void);
/* RS-485 (rs485.c) takes P17.5/P17.7: SW5/SW6 read released, camera stays off */
void board_rs485_claim(bool on);
bool board_rs485_claimed(void);

/* Raw 0..4095 in printed order VR1..VR4. Returns false until the SAR has
 * produced a result on all four channels. */
bool board_pots_read(uint16_t out[BOARD_POT_COUNT]);

#endif /* BOARD_IO_H */
