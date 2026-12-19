#ifndef CONTROL_H
#define CONTROL_H

#include "stm32g4xx.h"

void control_init(void);
void control_add_sample(int16_t accel_x, int16_t accel_y, int16_t accel_z, int16_t gyro_x, int16_t gyro_y, int16_t gyro_z);
void control_emergency_stop(void);

#endif
