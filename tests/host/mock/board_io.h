#pragma once
#include <stdbool.h>
#include <stdint.h>
#define BOARD_LED_COUNT 2U
void board_led_set(uint32_t i,bool on); void board_led_toggle(uint32_t i);
void board_cam_power(bool on);
bool board_cam_power_get(void);
void board_rs485_claim(bool on);
bool board_rs485_claimed(void);
