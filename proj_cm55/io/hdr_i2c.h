/* hdr_i2c.h — blocking byte transfers on the 3.3 V header I2C (GFX task only) */
#ifndef HDR_I2C_H
#define HDR_I2C_H

#include <stdint.h>
#include <stdbool.h>

bool hdr_i2c_write(uint8_t addr, const uint8_t *data, uint32_t len);
bool hdr_i2c_read(uint8_t addr, uint8_t *data, uint32_t len);

#endif /* HDR_I2C_H */
