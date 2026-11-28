#ifndef STEPPER_H
#define STEPPER_H

#include "stm32g4xx.h"

#define ZOOM 0
#define FOCUS 1

//speeds in steps per second (datasheet: 800pps max starting frequency at 4V)
#define MIN_PPS 100
#define MAX_PPS 800
#define START_PPS 400

#define JOG_STEPS 20 //steps moved per command, repeat the command to keep moving

#define STALL_THRESHOLD 2480 //adc counts, ~2.0V = ~196mA through 510mOhm x20, tune on hardware
#define STALL_TIME_MS 250 //current must stay above threshold this long

extern volatile uint16_t position[2];

void peripheral_tim6_init(void);
void stepper_move(uint8_t motor, int8_t dir);
void stepper_speed_up(void);
void stepper_speed_down(void);
void stepper_calibrate(void);
uint8_t stepper_calibrating(void);
uint8_t stepper_busy(void);
uint8_t stepper_tick_1ms(void);

#endif
