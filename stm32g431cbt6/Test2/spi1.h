#ifndef SPI1_H
#define SPI1_H

#include "stm32g4xx.h"

#define SPI_DEBUG 1 //1 = stream every new adc result out of spi1, 0 = spi1 off

//GPIOA, AF5
#define SPI1_NSS 4
#define SPI1_SCK 5
#define SPI1_MISO 6
#define SPI1_MOSI 7

//16 bit frames, top 4 bits say which motor, bottom 12 bits are the raw adc value
#define SPI_ID_FOCUS 0x1000
#define SPI_ID_ZOOM 0x2000

void peripheral_spi1_init(void);

#endif
