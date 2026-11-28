#include "gpio.h"

static void gpio_output(GPIO_TypeDef *port, uint8_t pin)
{
    port->BSRR = (1UL << (pin + 16)); //start low
    port->MODER &= ~(0x03UL << (pin*2)); //clear bits
    port->MODER |= (0x01UL << (pin*2)); //01 gives output mode
    port->OTYPER &= ~(0x01UL << pin); //push-pull output
    port->PUPDR &= ~(0x03UL << (pin*2)); //no pull up or pull down
}

void peripheral_gpio_init(void)
{

    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN; //enable gpio port a clock
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN; //enable gpio port b clock

    gpio_output(GPIOB, LED_PIN);

    //all driver inputs low: MODE = 0 selects IN/IN mode, INx = 0 lets the motor coast
    gpio_output(GPIOA, FOCUS_AIN1);
    gpio_output(GPIOA, FOCUS_AIN2);
    gpio_output(GPIOA, FOCUS_BIN1);
    gpio_output(GPIOA, FOCUS_BIN2);
    gpio_output(GPIOA, FOCUS_MODE);

    gpio_output(GPIOB, ZOOM_AIN1);
    gpio_output(GPIOB, ZOOM_AIN2);
    gpio_output(GPIOB, ZOOM_BIN1);
    gpio_output(GPIOB, ZOOM_BIN2);
    gpio_output(GPIOB, ZOOM_MODE);

}
