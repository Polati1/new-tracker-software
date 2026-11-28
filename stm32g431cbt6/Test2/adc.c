#include "adc.h"
#include "clock.h"

static void adc_start(ADC_TypeDef *adc)
{
    adc->CR &= ~(ADC_CR_DEEPPWD); //exit deep power down
    adc->CR |= ADC_CR_ADVREGEN; //enable adc voltage regulator
    delay_ms(1); //regulator startup (20us min)

    adc->CR &= ~(ADC_CR_ADCALDIF); //single ended calibration
    adc->CR |= ADC_CR_ADCAL; //start calibration
    while (adc->CR & ADC_CR_ADCAL);

    adc->SQR1 = (SENSE_CHANNEL << ADC_SQR1_SQ1_Pos); //1 conversion, channel 12
    adc->SMPR2 |= (0x07 << ADC_SMPR2_SMP12_Pos); //640.5 cycle sample time
    adc->CFGR |= (ADC_CFGR_CONT | ADC_CFGR_OVRMOD); //continuous, always keep newest result

    adc->ISR = ADC_ISR_ADRDY; //clear ready flag
    adc->CR |= ADC_CR_ADEN; //enable adc
    while (!(adc->ISR & ADC_ISR_ADRDY));

    adc->CR |= ADC_CR_ADSTART; //start converting
}

void peripheral_adc_init(void)
{

    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN; //enable adc1/adc2 clock
    ADC12_COMMON->CCR |= (0x03 << ADC_CCR_CKMODE_Pos); //adc clock = HCLK/4 = 42MHz

    GPIOB->MODER |= (0x03 << (FOCUS_SENSE_PIN*2)); //11 gives analog mode
    GPIOB->MODER |= (0x03 << (ZOOM_SENSE_PIN*2)); //11 gives analog mode

    adc_start(ADC1);
    adc_start(ADC2);

}

uint16_t peripheral_adc_read_zoom(void)
{
    return ADC2->DR;
}

uint16_t peripheral_adc_read_focus(void)
{
    return ADC1->DR;
}
