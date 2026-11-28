#include "usart2.h"

void peripheral_usart2_init(void)
{

    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;

    //configure RX to AF
    GPIOB->MODER &= ~(0x03 << (RX*2)); //clear bits
    GPIOB->MODER |= (0x02 << (RX*2)); //10 gives AF mode
    GPIOB->AFR[0] &= ~(0x0F << (RX*4)); //clear bits
    GPIOB->AFR[0] |= (0x07 << (RX*4)); //AF7 for USART2

    //configure TX to AF
    GPIOB->MODER &= ~(0x03 << (TX*2)); //clear bits
    GPIOB->MODER |= (0x02 << (TX*2)); //10 gives AF mode
    GPIOB->AFR[0] &= ~(0x0F << (TX*4)); //clear bits
    GPIOB->AFR[0] |= (0x07 << (TX*4)); //AF7 for USART2

    USART2->CR1 = 0; //disabled, 8 data bits, no parity, oversampling x16
    USART2->CR2 = 0; //1 stop bit, LSB first
    USART2->CR3 = USART_CR3_OVRDIS; //disable overrun functionality

    USART2->BRR = (SystemCoreClock / BAUD_RATE); //configure the baud rate register

    USART2->CR1 |= USART_CR1_RXNEIE; //interrupt on every received byte
    NVIC_SetPriority(USART2_IRQn, 2);
    NVIC_EnableIRQ(USART2_IRQn);

    //enable UART
    USART2->CR1 |= USART_CR1_TE; //enable transmitter
    USART2->CR1 |= USART_CR1_RE; //enable receiver
    USART2->CR1 |= USART_CR1_UE; //enable uart

}

void peripheral_usart2_transmit(uint8_t tx_data)
{

    while(!(USART2->ISR & USART_ISR_TXE)); //wait until tx reg is empty

    USART2->TDR = tx_data;
}
