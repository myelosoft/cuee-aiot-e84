/*******************************************************************************
 * sensor_hub.h — CM33 sensor task: polls every on-module and base-board
 * sensor owned by CM33 and publishes the result to shared memory (shm.s33).
 ******************************************************************************/
#ifndef SENSOR_HUB_H
#define SENSOR_HUB_H

#include <stdbool.h>

bool sensor_hub_start(void);
void sensor_hub_request_compass_reset(void);

#endif /* SENSOR_HUB_H */
