#include <stdint.h>
#include "stm32g4xx.h"
#include "clock.h"
#include "gpio.h"
#include "usart2.h"
#include "spi1.h"
#include "adc.h"
#include "stepper.h"

#define IDLE_TIMEOUT_MS 1000 //back to idle after no commands and no movement

volatile uint8_t command = 0;

static void send_positions(uint16_t zoom, uint16_t focus)
{
    peripheral_usart2_transmit('S');
    peripheral_usart2_transmit('T');
    peripheral_usart2_transmit(zoom & 0xFF); //low byte first
    peripheral_usart2_transmit(zoom >> 8);
    peripheral_usart2_transmit(focus & 0xFF);
    peripheral_usart2_transmit(focus >> 8);
}

static void send_calibrated(void)
{
    peripheral_usart2_transmit('S');
    peripheral_usart2_transmit('T');
    peripheral_usart2_transmit('C');
}

int main(void)
{

    //core clocks
    clock_init();
    __enable_irq();

    //peripherals
    peripheral_gpio_init();
    peripheral_spi1_init();
    peripheral_adc_init();
    peripheral_usart2_init();
    peripheral_tim6_init();

    uint32_t last_ms = millis_counter;
    uint32_t last_command_ms = 0;
    uint16_t cal_led_ms = 0;
    uint16_t cmd_led_ms = 0;
    uint8_t idle = 1;
    uint16_t sent_zoom = position[ZOOM];
    uint16_t sent_focus = position[FOCUS];

    while (1)
    {

        //new command packet
        if (command)
        {
            uint8_t c = command;
            command = 0;

            switch (c)
            {
                case '1': stepper_move(ZOOM, -1); break;
                case '2': stepper_move(ZOOM, 1); break;
                case '3': stepper_move(FOCUS, -1); break;
                case '4': stepper_move(FOCUS, 1); break;
                case 'U': stepper_speed_up(); break;
                case 'D': stepper_speed_down(); break;
                case 'C': stepper_calibrate(); break;
            }

            idle = 0;
            last_command_ms = millis_counter;
            cmd_led_ms = 50;
        }

        //1ms tasks
        if (millis_counter != last_ms)
        {
            last_ms = millis_counter;

            if (stepper_tick_1ms())
            {
                send_calibrated();
                cal_led_ms = 300;
            }

            if (cal_led_ms) cal_led_ms--;
            if (cmd_led_ms) cmd_led_ms--;

            if (!stepper_busy() && (millis_counter - last_command_ms) > IDLE_TIMEOUT_MS) idle = 1;

            //led priority: calibration > command > idle heartbeat > off
            if (cal_led_ms)
            {
                if ((cal_led_ms % 100) >= 50) LED_ON; else LED_OFF; //3 blinks, 100ms period
            }
            else if (cmd_led_ms)
            {
                LED_ON; //single 50ms blink
            }
            else if (idle)
            {
                if ((millis_counter % 1000) < 100) LED_ON; else LED_OFF; //1Hz, 10% duty
            }
            else
            {
                LED_OFF;
            }
        }

        //report position whenever it changes (raw counts are meaningless during calibration)
        if (!stepper_calibrating() && (position[ZOOM] != sent_zoom || position[FOCUS] != sent_focus))
        {
            sent_zoom = position[ZOOM];
            sent_focus = position[FOCUS];
            send_positions(sent_zoom, sent_focus);
        }

    }

    return 0;
}

void USART2_IRQHandler(void)
{

    static uint8_t header = 0;
    uint8_t c = USART2->RDR; //reading clears RXNE

    if (header == 2 && (c == '1' || c == '2' || c == '3' || c == '4' || c == 'U' || c == 'D' || c == 'C'))
    {
        command = c;
        header = 0;
    }
    else if (c == 'S')
    {
        header = 1;
    }
    else if (c == 'T' && header == 1)
    {
        header = 2;
    }
    else
    {
        header = 0;
    }

}
