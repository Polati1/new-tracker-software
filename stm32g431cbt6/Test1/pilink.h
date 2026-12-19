#ifndef PILINK_H
#define PILINK_H

#include "stm32g4xx.h"

//---Raspberry Pi -> IMU board packets (UART, receive only)---
//byte 0      0xAA
//byte 1      0x55
//byte 2      type
//byte 3..    payload (PIXEL only)
//last byte   checksum (sum of the type and payload bytes)
//
//PIXEL payload, 16 bytes, 4 floats little endian:
//  error x, error y, error velocity x, error velocity y
//  (in MANUAL mode error x and error y carry the joystick values instead)
//STOP and MODE have no payload
#define PILINK_HEADER_1 0xAA
#define PILINK_HEADER_2 0x55
#define PILINK_TYPE_PIXEL 0x01
#define PILINK_TYPE_STOP 0x02
#define PILINK_TYPE_MODE 0x03
#define PILINK_PIXEL_PAYLOAD_LENGTH 16

#define PILINK_PIXEL_TIMEOUT_MS 100 //pixel data older than this is treated as 0 (target lost / pi stopped)

//modes, each MODE packet moves to the next one: STABILIZE -> TRACK -> MANUAL -> STABILIZE
#define MODE_STABILIZE 0 //pure LOS stabilization, pixel data ignored
#define MODE_TRACK 1 //pixel errors drive the gimbal
#define MODE_MANUAL 2 //joystick values drive the gimbal

void pilink_receive_byte(uint8_t rx_data);
uint8_t pilink_get_mode(void);
uint8_t pilink_get_pixel(float *error_x, float *error_y, float *velocity_x, float *velocity_y);

#endif
