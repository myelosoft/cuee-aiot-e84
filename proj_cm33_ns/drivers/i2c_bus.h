/*******************************************************************************
 * i2c_bus.h — 1.8 V on-module sensor I2C bus (SCB0, P8.0 SCL / P8.1 SDA)
 *
 * Devices on this bus (KIT_PSE84_AI SoM):
 *   0x68  BMI270  IMU
 *   0x77  DPS368  pressure
 *   0x44  SHT40   temperature / humidity
 *
 * Every public call takes a FreeRTOS mutex, so any CM33 task may use the bus.
 * Bring-up details (bus recovery, SCB disable before re-init, divider setup,
 * desync recovery) follow the field notes in the TESAIoT SDK sensor_i2c.c
 * (Apache-2.0) — see docs/CREDITS.md.
 ******************************************************************************/
#ifndef I2C_BUS_H
#define I2C_BUS_H

#include <stdint.h>
#include <stdbool.h>

bool i2c_bus_init(void);
bool i2c_bus_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, uint16_t len);
bool i2c_bus_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, uint16_t len);
bool i2c_bus_write_byte(uint8_t addr, uint8_t reg, uint8_t value);
bool i2c_bus_read_byte(uint8_t addr, uint8_t reg, uint8_t *value);
bool i2c_bus_write_raw(uint8_t addr, const uint8_t *data, uint16_t len);
bool i2c_bus_read_raw(uint8_t addr, uint8_t *data, uint16_t len);
int  i2c_bus_scan(uint8_t *found, int max_found);

#endif /* I2C_BUS_H */
