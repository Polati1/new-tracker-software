#include "spi1.h"

static uint8_t dma_frame[CHAIN_FRAME_LENGTH]; //frame currently being clocked out by the yaw master (read by DMA)
static uint8_t next_frame[CHAIN_FRAME_LENGTH]; //latest frame from the control loop, sent on the next transfer


//reset SPI1 and DMA, load the latest frame and wait for the yaw master to clock it out
static void peripheral_spi1_arm(void)
{

    //reset SPI1, this clears the tx fifo and the bit counter so every frame starts in sync
    RCC->APB2RSTR |= RCC_APB2RSTR_SPI1RST;
    RCC->APB2RSTR &= ~(RCC_APB2RSTR_SPI1RST);

    //stop the dma channel and clear its flags
    DMA1_Channel1->CCR &= ~(DMA_CCR_EN);
    DMA1->IFCR = DMA_IFCR_CGIF1;

    //copy the latest frame into the dma buffer (interrupts off so the frame is never half updated)
    __disable_irq();
    for (uint8_t i = 0; i < CHAIN_FRAME_LENGTH; i++)
    {
        dma_frame[i] = next_frame[i];
    }
    __enable_irq();

    //restart the dma channel
    DMA1_Channel1->CNDTR = CHAIN_FRAME_LENGTH;
    DMA1_Channel1->CCR |= DMA_CCR_EN;

    //slave, transmit only (MISO is the data line), CPOL 0, CPHA 0, MSB first, hardware NSS
    SPI1->CR1 = SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE;
    //8 bit data, tx buffer dma enabled
    SPI1->CR2 = (0x07 << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH | SPI_CR2_TXDMAEN;
    //enable SPI, the tx fifo is filled from dma straight away
    SPI1->CR1 |= SPI_CR1_SPE;

}


void peripheral_spi1_init(void)
{

    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN; //enable spi1 clock
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN; //enable dma1 clock
    RCC->AHB1ENR |= RCC_AHB1ENR_DMAMUX1EN; //enable dmamux clock
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN; //enable gpio port a clock
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN; //enable syscfg exti mux clock

    //PA4 (NSS), PA5 (SCK), PA6 (MISO) to AF5
    for (uint8_t pin = SPI1_NSS; pin <= SPI1_MISO; pin++)
    {
        GPIOA->MODER &= ~(0x03UL << (pin*2)); //clear bits
        GPIOA->MODER |= (0x02UL << (pin*2)); //10 gives AF mode
        GPIOA->OSPEEDR |= (0x03UL << (pin*2)); //high speed
        GPIOA->PUPDR &= ~(0x03UL << (pin*2)); //no pull up or pull down
        GPIOA->AFR[0] &= ~(0x0FUL << (pin*4)); //clear bits
        GPIOA->AFR[0] |= (0x05UL << (pin*4)); //AF5 for SPI1
    }
    GPIOA->PUPDR |= (0x01UL << (SPI1_NSS*2)); //internal pull up on NSS (see schematic note)

    //dma1 channel 1 <- dmamux channel 0 <- SPI1_TX request
    DMAMUX1_Channel0->CCR = SPI1_TX_DMA_REQUEST;
    DMA1_Channel1->CCR = 0; //disabled, 8 bit memory and peripheral size
    DMA1_Channel1->CPAR = (uint32_t)&SPI1->DR; //destination is the spi data register
    DMA1_Channel1->CMAR = (uint32_t)dma_frame; //source is the frame buffer
    DMA1_Channel1->CCR |= DMA_CCR_DIR; //memory to peripheral
    DMA1_Channel1->CCR |= DMA_CCR_MINC; //increment memory address
    DMA1_Channel1->CCR |= DMA_CCR_PL; //very high priority

    //NSS rising edge (end of a frame) interrupt on PA4
    SYSCFG->EXTICR[1] &= ~(SYSCFG_EXTICR2_EXTI4); //route port A to EXTI4
    EXTI->RTSR1 |= EXTI_RTSR1_RT4; //enable rising edge trigger for EXTI4
    EXTI->FTSR1 &= ~(EXTI_FTSR1_FT4); //disable falling edge trigger for EXTI4
    EXTI->PR1 = EXTI_PR1_PIF4; //write a 1 to clear the pending flag
    EXTI->IMR1 |= EXTI_IMR1_IM4; //unmask EXTI4 interrupt

    NVIC_ClearPendingIRQ(EXTI4_IRQn); //clear nvic pending irqn to be safe
    NVIC_SetPriority(EXTI4_IRQn, SPI1_NSS_PRIORITY);
    NVIC_EnableIRQ(EXTI4_IRQn);

    //next_frame starts as all zeros, which the motor boards reject (no header) until the control loop runs
    peripheral_spi1_arm();

}


//copy a complete frame for the next transfer. Call with interrupts disabled.
void peripheral_spi1_set_next_frame(const uint8_t *frame)
{

    for (uint8_t i = 0; i < CHAIN_FRAME_LENGTH; i++)
    {
        next_frame[i] = frame[i];
    }

}


//NSS went high: the yaw master finished a frame, prepare the next one
void EXTI4_IRQHandler(void)
{

    if (EXTI->PR1 & EXTI_PR1_PIF4)
    {
        EXTI->PR1 = EXTI_PR1_PIF4; //write a 1 to EXTI4 pending bit to clear flag
        peripheral_spi1_arm();
    }

}
