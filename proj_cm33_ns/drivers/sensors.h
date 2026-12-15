/*******************************************************************************
 * sensors.h — on-module sensor drivers (CM33_NS)
 *
 *   BMI270  6-axis IMU            SCB0 I2C 0x68   (1.8 V)
 *   BMM350  3-axis magnetometer   I3C  0x15       (P3.0 / P3.1)
 *   DPS368  pressure + temp       SCB0 I2C 0x77
 *   SHT40   temp + humidity       SCB0 I2C 0x44
 *
 * All functions are blocking and must be called from a task (they sleep with
 * vTaskDelay where the datasheet asks for a wait).
 ******************************************************************************/
#ifndef SENSORS_H
#define SENSORS_H

#include <stdint.h>
#include <stdbool.h>

#define BMI270_ADDR     (0x68U)
#define DPS368_ADDR     (0x77U)
#define SHT40_ADDR      (0x44U)
#define BMM350_ADDR     (0x15U)

/* BMI270: accel +/-8 g (m/s^2), gyro +/-2000 dps (deg/s) */
bool bmi270_init(void);
bool bmi270_read(float acc[3], float gyr[3], float *temp_c);

/* DPS368: one-shot temperature + pressure, 8x oversampling */
bool dps368_init(void);
bool dps368_read(float *pressure_hpa, float *temp_c);

/* SHT40: high-precision single shot */
bool sht40_init(void);
bool sht40_read(float *temp_c, float *rh_pct);

/* BMM350 over I3C (SETAASA, static address used as dynamic address) */
bool bmm350_init(void);
bool bmm350_read(float mag_ut[3]);

/* Compass helper: auto hard-iron calibration + circular moving average */
void  compass_reset(void);
float compass_heading(const float mag_ut[3], bool *cal_valid);

#endif /* SENSORS_H */
