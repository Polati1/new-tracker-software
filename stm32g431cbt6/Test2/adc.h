#ifndef ADC_H
#define ADC_H

#include "stm32g4xx.h"

//INA180 current sense outputs (GPIOB), both on channel 12
#define FOCUS_SENSE_PIN 1 //PB1 = ADC1_IN12
#define ZOOM_SENSE_PIN 2 //PB2 = ADC2_IN12
#define SENSE_CHANNEL 12

void peripheral_adc_init(void);
uint16_t peripheral_adc_read_zoom(void);
uint16_t peripheral_adc_read_focus(void);

#endif
