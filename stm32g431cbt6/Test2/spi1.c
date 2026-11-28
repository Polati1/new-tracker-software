#include "spi1.h"

void peripheral_spi1_init(void)
{

    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;

    //PA4-PA7 to AF5
    for (uint8_t pin = SPI1_NSS; pin <= SPI1_MOSI; pin++)
    {
        GPIOA->MODER &= ~(0x03UL << (pin*2)); //clear bits
        GPIOA->MODER |= (0x02UL << (pin*2)); //10 gives AF mode
        GPIOA->OSPEEDR |= (0x03UL << (pin*2)); //high speed
        GPIOA->AFR[0] &= ~(0x0FUL << (pin*4)); //clear bits
        GPIOA->AFR[0] |= (0x05UL << (pin*4)); //AF5 for SPI1
    }

    //master, transmit only, PCLK/32 = 5.25MHz, CPOL 0, CPHA 0, MSB first
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | (0x04 << SPI_CR1_BR_Pos);
    //16 bit data, hardware NSS output pulsed high between frames
    SPI1->CR2 = (0x0F << SPI_CR2_DS_Pos) | SPI_CR2_SSOE | SPI_CR2_NSSP;

#if SPI_DEBUG
    SPI1->CR1 |= SPI_CR1_SPE; //enable SPI

    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN; //adc clock, needed to write the adc register below
    ADC1->IER |= ADC_IER_EOCIE; //interrupt on every new adc1 result

    NVIC_SetPriority(ADC1_2_IRQn, 3); //lowest of the program's interrupts, never delays stepping
    NVIC_EnableIRQ(ADC1_2_IRQn);
#endif

}

#if SPI_DEBUG
void ADC1_2_IRQHandler(void)
{
    //adc1 and adc2 convert side by side, so send both on every adc1 result
    *(volatile uint16_t *)&SPI1->DR = SPI_ID_FOCUS | ADC1->DR; //16 bit write = one frame, reading DR clears EOC
    *(volatile uint16_t *)&SPI1->DR = SPI_ID_ZOOM | ADC2->DR;
}
#endif
