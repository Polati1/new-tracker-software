#include <stdint.h>
#include "stm32g4xx.h"
#include "spi1.h"
#include "spi2.h"
#include "gpio.h"
#include "clock.h"
#include "usart2.h"
#include "icm40609d.h"
#include "control.h"

volatile uint8_t txb[13];
volatile uint8_t imu[13];

int main(void)
{

    //core clocks
    clock_init();
    __enable_irq();

    //control loop gains (before any packet or sample can arrive)
    control_init();

    //peripherals
    peripheral_gpio_init();
    peripheral_spi2_init_interrupt();
    peripheral_usart2_init(); //raspberry pi link (receive only)
    peripheral_spi1_init(); //daisy chain (transmit only)

    //sensors
    sensor_icm40609d_startup_interrupt();

    int16_t accel_x = 0;
    int16_t accel_y = 0;
    int16_t accel_z = 0;
    int16_t gyro_x = 0;
    int16_t gyro_y = 0;
    int16_t gyro_z = 0;

    while(1)
    {

        if (peripheral_spi2_multi_byte_get_finished()) {

            peripheral_spi2_multi_byte_set_finished(0);

            __disable_irq();

            accel_x = -((int16_t)((imu[1] << 8) | imu[2]));
            accel_y = (int16_t)((imu[3] << 8) | imu[4]);
            accel_z = (int16_t)((imu[5] << 8) | imu[6]);

            gyro_x = -((int16_t)((imu[7] << 8) | imu[8]));
            gyro_y = ((int16_t)((imu[9] << 8) | imu[10]));
            gyro_z = ((int16_t)((imu[11] << 8) | imu[12]));

            __enable_irq();

            //filter, horizon loop, rate loop and chain frame (every 8th sample)
            control_add_sample(accel_x, accel_y, accel_z, gyro_x, gyro_y, gyro_z);

        }

    }

    return 0;
}

void EXTI15_10_IRQHandler(void)
{

    if (EXTI->PR1 & EXTI_PR1_PIF11) {

        EXTI->PR1 = (EXTI_PR1_PIF11); //write a 1 to EXTI11 pending bit to clear flag

        sensor_icm40609d_burst_transfer_interrupt(0x1F, (uint8_t *)txb, (uint8_t *)imu, 13);

    }

}
