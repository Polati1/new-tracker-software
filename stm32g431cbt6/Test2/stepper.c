#include "stepper.h"
#include "gpio.h"
#include "adc.h"

#define CAL_OFF 0
#define CAL_FIND_IN 1
#define CAL_FIND_OUT 2
#define CAL_CENTER 3

//steps counted while stalled against the end stop before it is detected
#define STALL_STEPS ((STALL_TIME_MS * MAX_PPS) / 1000)

//full step, two phase on, datasheet excitation sequence (bit0 AIN1, bit1 AIN2, bit2 BIN1, bit3 BIN2)
static const uint8_t step_table[4] = {0x09, 0x05, 0x06, 0x0A};

volatile uint16_t position[2] = {32768, 32768};
static volatile uint16_t target[2] = {32768, 32768};
static uint8_t phase[2];
static uint16_t max_position[2] = {65535, 65535};
static uint8_t calibrated[2];
static uint16_t current[2];
static uint16_t stall_ms[2];
static uint16_t speed = START_PPS;
static uint8_t cal_state = CAL_OFF;
static uint8_t cal_motor;

static uint32_t bsrr(uint8_t on, uint8_t pin)
{
    return on ? (1UL << pin) : (1UL << (pin + 16));
}

static void coil_write(uint8_t motor, uint8_t bits)
{
    if (motor == ZOOM)
    {
        GPIOB->BSRR = bsrr(bits & 1, ZOOM_AIN1) | bsrr(bits & 2, ZOOM_AIN2) | bsrr(bits & 4, ZOOM_BIN1) | bsrr(bits & 8, ZOOM_BIN2);
    }
    else
    {
        GPIOA->BSRR = bsrr(bits & 1, FOCUS_AIN1) | bsrr(bits & 2, FOCUS_AIN2) | bsrr(bits & 4, FOCUS_BIN1) | bsrr(bits & 8, FOCUS_BIN2);
    }
}

static void set_rate(uint16_t pps)
{
    TIM6->ARR = (1000000 / pps) - 1;
}

static void set_motor(uint8_t motor, uint16_t pos, uint16_t tgt)
{
    __disable_irq();
    position[motor] = pos;
    target[motor] = tgt;
    __enable_irq();
    stall_ms[motor] = 0;
}

void peripheral_tim6_init(void)
{

    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;

    TIM6->PSC = (SystemCoreClock / 1000000) - 1; //1MHz timer tick
    set_rate(speed);
    TIM6->CR1 |= TIM_CR1_ARPE; //speed changes take effect on the next step
    TIM6->EGR = TIM_EGR_UG; //load prescaler
    TIM6->SR = 0; //clear update flag
    TIM6->DIER |= TIM_DIER_UIE; //interrupt on every step period

    NVIC_SetPriority(TIM6_DAC_IRQn, 1);
    NVIC_EnableIRQ(TIM6_DAC_IRQn);

    TIM6->CR1 |= TIM_CR1_CEN;

}

void stepper_move(uint8_t motor, int8_t dir)
{
    if (cal_state != CAL_OFF) return;

    int32_t new_target = position[motor] + dir * JOG_STEPS;
    if (new_target < 0) new_target = 0;
    if (new_target > max_position[motor]) new_target = max_position[motor];

    target[motor] = new_target;
}

void stepper_speed_up(void)
{
    speed += speed / 20;
    if (speed > MAX_PPS) speed = MAX_PPS;
    if (cal_state == CAL_OFF) set_rate(speed);
}

void stepper_speed_down(void)
{
    speed -= speed / 20;
    if (speed < MIN_PPS) speed = MIN_PPS;
    if (cal_state == CAL_OFF) set_rate(speed);
}

void stepper_calibrate(void)
{
    set_motor(FOCUS, position[FOCUS], position[FOCUS]); //stop focus
    set_rate(MAX_PPS);
    cal_motor = ZOOM;
    cal_state = CAL_FIND_IN;
    set_motor(ZOOM, 65535, 0); //run in until the end stop
}

uint8_t stepper_calibrating(void)
{
    return (cal_state != CAL_OFF);
}

uint8_t stepper_busy(void)
{
    return (cal_state != CAL_OFF) || (position[ZOOM] != target[ZOOM]) || (position[FOCUS] != target[FOCUS]);
}

//called once a stall is confirmed, returns 1 if the position was re-referenced
static uint8_t end_stop(uint8_t m)
{
    if (cal_state != CAL_OFF && m == cal_motor)
    {
        if (cal_state == CAL_FIND_IN)
        {
            set_motor(m, 0, 65535); //zero here, run out until the other end stop
            cal_state = CAL_FIND_OUT;
        }
        else if (cal_state == CAL_FIND_OUT)
        {
            max_position[m] = position[m] - STALL_STEPS;
            set_motor(m, max_position[m], max_position[m] / 2); //go to the middle
            cal_state = CAL_CENTER;
        }
        return 0;
    }

    if (target[m] < position[m])
    {
        set_motor(m, 0, 0); //hit the in end stop
        return 1;
    }

    if (calibrated[m])
    {
        set_motor(m, max_position[m], max_position[m]); //hit the out end stop
        return 1;
    }

    set_motor(m, position[m], position[m]); //out end unknown before calibration, just stop
    return 0;
}

uint8_t stepper_tick_1ms(void)
{
    uint8_t event = 0;

    //slow filter so short current spikes are ignored
    current[ZOOM] = (current[ZOOM] * 15 + peripheral_adc_read_zoom()) / 16;
    current[FOCUS] = (current[FOCUS] * 15 + peripheral_adc_read_focus()) / 16;

    for (uint8_t m = 0; m < 2; m++)
    {
        if ((position[m] != target[m]) && (current[m] > STALL_THRESHOLD)) stall_ms[m]++;
        else stall_ms[m] = 0;

        if (stall_ms[m] >= STALL_TIME_MS)
        {
            event |= end_stop(m);
        }
    }

    if (cal_state == CAL_CENTER && position[cal_motor] == target[cal_motor])
    {
        calibrated[cal_motor] = 1;

        if (cal_motor == ZOOM)
        {
            cal_motor = FOCUS;
            cal_state = CAL_FIND_IN;
            set_motor(FOCUS, 65535, 0);
        }
        else
        {
            cal_state = CAL_OFF;
            set_rate(speed);
            event = 1;
        }
    }

    return event;
}

void TIM6_DAC_IRQHandler(void)
{

    TIM6->SR = 0; //clear update flag

    for (uint8_t m = 0; m < 2; m++)
    {
        if (position[m] < target[m])
        {
            phase[m]++;
            position[m]++;
            coil_write(m, step_table[phase[m] & 3]);
        }
        else if (position[m] > target[m])
        {
            phase[m]--;
            position[m]--;
            coil_write(m, step_table[phase[m] & 3]);
        }
        else
        {
            coil_write(m, 0); //all inputs low, motor coasts (not braking)
        }
    }

}
