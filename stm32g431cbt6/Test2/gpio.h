#ifndef GPIO_H
#define GPIO_H
#include "stm32g4xx.h"

//status led (GPIOB)
#define LED_PIN 7

//focus motor MOT1 (GPIOA), BIN1/BIN2 swapped as phase B is inverted on the connector
#define FOCUS_AIN1 8
#define FOCUS_AIN2 9
#define FOCUS_BIN1 11
#define FOCUS_BIN2 10
#define FOCUS_MODE 12

//zoom motor MOT2 (GPIOB)
#define ZOOM_AIN1 11
#define ZOOM_AIN2 12
#define ZOOM_BIN1 13
#define ZOOM_BIN2 14
#define ZOOM_MODE 15

#define LED_ON (GPIOB->BSRR = (1UL << LED_PIN))
#define LED_OFF (GPIOB->BSRR = (1UL << (LED_PIN + 16)))

void peripheral_gpio_init(void);

#endif
