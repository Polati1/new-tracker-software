#ifndef SPI1_H
#define SPI1_H

#include "stm32g4xx.h"

//GPIOA, AF5. This board is the last slave of the daisy chain, it only transmits.
#define SPI1_NSS 4
#define SPI1_SCK 5
#define SPI1_MISO 6

#define SPI1_NSS_PRIORITY 1 //chain must be re-armed before the yaw master starts the next frame
#define SPI1_TX_DMA_REQUEST 11 //DMAMUX request id for SPI1_TX

//---Daisy chain frame (must match the motor board firmware)---
//byte 0      header
//byte 1      type (RUN or STOP)
//byte 2..5   yaw motor command (float, little endian)
//byte 6..9   pitch motor command (float, little endian)
//byte 10     frame counter (changes every control cycle)
//byte 11     checksum (sum of bytes 0..10)
#define CHAIN_FRAME_LENGTH 12
#define CHAIN_HEADER 0xA5
#define CHAIN_TYPE_RUN 0x01
#define CHAIN_TYPE_STOP 0x02
#define CHAIN_YAW_INDEX 2
#define CHAIN_PITCH_INDEX 6
#define CHAIN_COUNTER_INDEX 10
#define CHAIN_CHECKSUM_INDEX 11

void peripheral_spi1_init(void);
void peripheral_spi1_set_next_frame(const uint8_t *frame);

#endif
