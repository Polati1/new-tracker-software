#include "pilink.h"
#include "control.h"
#include "clock.h"

//parser states
#define STATE_HEADER_1 0
#define STATE_HEADER_2 1
#define STATE_TYPE 2
#define STATE_PAYLOAD 3
#define STATE_CHECKSUM 4

#define MAX_VALID_VALUE 1000000.0f //anything larger (or NaN) is rejected

//parser variables, only used inside the usart2 interrupt
static uint8_t state = STATE_HEADER_1;
static uint8_t packet_type = 0;
static uint8_t payload[PILINK_PIXEL_PAYLOAD_LENGTH];
static uint8_t payload_length = 0;
static uint8_t payload_index = 0;
static uint8_t checksum = 0;

//latest received data, written in the interrupt, read by the control loop
static volatile float pixel_error_x = 0.0f;
static volatile float pixel_error_y = 0.0f;
static volatile float pixel_velocity_x = 0.0f;
static volatile float pixel_velocity_y = 0.0f;
static volatile uint32_t pixel_received_ms = 0;
static volatile uint8_t pixel_received = 0;
static volatile uint8_t mode = MODE_STABILIZE;


//rebuild a little endian float from 4 bytes
static float bytes_to_float(const uint8_t *bytes)
{

    float value = 0.0f;
    uint8_t *value_bytes = (uint8_t *)&value;

    for (uint8_t i = 0; i < 4; i++)
    {
        value_bytes[i] = bytes[i];
    }

    return value;

}


//returns 1 if the value is a normal number (not NaN, not huge)
static uint8_t is_valid_value(float value)
{

    if (value != value) return 0; //NaN is never equal to itself
    if (value > MAX_VALID_VALUE) return 0;
    if (value < -MAX_VALID_VALUE) return 0;

    return 1;

}


//a complete packet with a correct checksum has arrived
static void handle_packet(void)
{

    if (packet_type == PILINK_TYPE_STOP)
    {
        control_emergency_stop();
    }
    else if (packet_type == PILINK_TYPE_MODE)
    {
        mode++;
        if (mode > MODE_MANUAL) mode = MODE_STABILIZE;
    }
    else if (packet_type == PILINK_TYPE_PIXEL)
    {
        float error_x = bytes_to_float(&payload[0]);
        float error_y = bytes_to_float(&payload[4]);
        float velocity_x = bytes_to_float(&payload[8]);
        float velocity_y = bytes_to_float(&payload[12]);

        if (!is_valid_value(error_x) || !is_valid_value(error_y)) return;
        if (!is_valid_value(velocity_x) || !is_valid_value(velocity_y)) return;

        pixel_error_x = error_x;
        pixel_error_y = error_y;
        pixel_velocity_x = velocity_x;
        pixel_velocity_y = velocity_y;
        pixel_received_ms = millis_counter;
        pixel_received = 1;
    }

}


//called from the usart2 interrupt for every received byte
void pilink_receive_byte(uint8_t rx_data)
{

    switch (state)
    {
        case STATE_HEADER_1:
            if (rx_data == PILINK_HEADER_1) state = STATE_HEADER_2;
            break;

        case STATE_HEADER_2:
            if (rx_data == PILINK_HEADER_2) state = STATE_TYPE;
            else if (rx_data == PILINK_HEADER_1) state = STATE_HEADER_2; //repeated first header byte
            else state = STATE_HEADER_1;
            break;

        case STATE_TYPE:
            packet_type = rx_data;
            checksum = rx_data;
            payload_index = 0;

            if (packet_type == PILINK_TYPE_PIXEL)
            {
                payload_length = PILINK_PIXEL_PAYLOAD_LENGTH;
                state = STATE_PAYLOAD;
            }
            else if (packet_type == PILINK_TYPE_STOP || packet_type == PILINK_TYPE_MODE)
            {
                payload_length = 0;
                state = STATE_CHECKSUM;
            }
            else
            {
                state = STATE_HEADER_1; //unknown type
            }
            break;

        case STATE_PAYLOAD:
            payload[payload_index] = rx_data;
            checksum += rx_data;
            payload_index++;
            if (payload_index >= payload_length) state = STATE_CHECKSUM;
            break;

        case STATE_CHECKSUM:
            if (rx_data == checksum) handle_packet();
            state = STATE_HEADER_1;
            break;

        default:
            state = STATE_HEADER_1;
            break;
    }

}


uint8_t pilink_get_mode(void)
{

    return mode;

}


//copy the latest pixel data, returns 1 if it is fresh, 0 if it is missing or too old
uint8_t pilink_get_pixel(float *error_x, float *error_y, float *velocity_x, float *velocity_y)
{

    uint8_t fresh = 0;

    __disable_irq();

    *error_x = pixel_error_x;
    *error_y = pixel_error_y;
    *velocity_x = pixel_velocity_x;
    *velocity_y = pixel_velocity_y;

    if (pixel_received && ((millis_counter - pixel_received_ms) < PILINK_PIXEL_TIMEOUT_MS)) fresh = 1;

    __enable_irq();

    return fresh;

}
