/**
 * ultrasonic.c — see ultrasonic.h.
 */
#include "ultrasonic.h"

#define TRIGGER_US      10u
#define US_PER_CM       58u
#define MIN_ECHO_US     (2u * US_PER_CM)     /* 2 cm   */
#define MAX_ECHO_US     (400u * US_PER_CM)   /* 400 cm */

/**
 * Busy-wait on the Cortex-M4 cycle counter. HAL_Delay resolves milliseconds;
 * the trigger pulse needs microseconds, and 10 us of spinning is cheaper than
 * tying up another timer for it.
 */
static void delay_us(uint32_t us)
{
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SystemCoreClock / 1000000u);

    while ((DWT->CYCCNT - start) < cycles) {
    }
}

void ultrasonic_init(ultrasonic_t *u)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    u->width_us = 0;
    u->fresh = false;
    HAL_GPIO_WritePin(u->trig_port, u->trig_pin, GPIO_PIN_RESET);

    /* CH1 resets the counter on the rising edge; CH2 captures the falling
       edge and raises the interrupt that ends a measurement. */
    HAL_TIM_IC_Start(u->htim, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(u->htim, TIM_CHANNEL_2);
}

void ultrasonic_trigger(ultrasonic_t *u)
{
    u->fresh = false;
    HAL_GPIO_WritePin(u->trig_port, u->trig_pin, GPIO_PIN_SET);
    delay_us(TRIGGER_US);
    HAL_GPIO_WritePin(u->trig_port, u->trig_pin, GPIO_PIN_RESET);
}

int16_t ultrasonic_read_cm10(ultrasonic_t *u)
{
    uint32_t width;

    if (!u->fresh) {
        return -1;
    }
    u->fresh = false;
    width = u->width_us;

    /* With nothing in range the module still ends its echo, after ~30 ms;
       that and anything implausibly short are not distances. */
    if (width < MIN_ECHO_US || width > MAX_ECHO_US) {
        return -1;
    }
    return (int16_t)(width * 10u / US_PER_CM);
}

void ultrasonic_on_capture(ultrasonic_t *u, TIM_HandleTypeDef *htim)
{
    if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2) {
        u->width_us = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);
        u->fresh = true;
    }
}
