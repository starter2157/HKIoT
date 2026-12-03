/**
 * ultrasonic.h — HY-SRF05 / HC-SR04 range finder.
 *
 * The echo is timed by hardware: TIM4 in PWM-input mode resets its counter on
 * the echo's rising edge and captures the falling edge in CCR2, so CCR2 is the
 * pulse width in microseconds with no software timing involved. Distance is
 * width / 58 cm, the round trip at the speed of sound.
 *
 * The echo pin outputs 5 V. PB6 is a 5 V-tolerant (FT) pin on the F411
 * (DS10314, Table 8) while it is a digital or timer input, so the echo can be
 * wired straight to D10; a divider is optional. Not every pin is FT — check
 * the datasheet before moving it. See docs/SETUP.md § 2.3.
 */
#ifndef ULTRASONIC_H
#define ULTRASONIC_H

#include <stdbool.h>

#include "stm32f4xx_hal.h"

typedef struct {
    /* Filled in by the caller before first use. */
    TIM_HandleTypeDef *htim;       /**< PWM input on CH1, 1 us tick */
    GPIO_TypeDef      *trig_port;
    uint16_t           trig_pin;

    /* Private: written from the capture interrupt. */
    volatile uint32_t  width_us;
    volatile bool      fresh;
} ultrasonic_t;

/** Start the capture and the cycle counter used for the trigger pulse. */
void ultrasonic_init(ultrasonic_t *u);

/** Send the 10 us trigger pulse. Read the result at least 40 ms later. */
void ultrasonic_trigger(ultrasonic_t *u);

/**
 * Distance from the last echo, in tenths of a cm, or -1 if no echo arrived
 * since the trigger or it was outside the sensor's 2-400 cm range.
 */
int16_t ultrasonic_read_cm10(ultrasonic_t *u);

/** Call from HAL_TIM_IC_CaptureCallback when htim is this sensor's timer. */
void ultrasonic_on_capture(ultrasonic_t *u, TIM_HandleTypeDef *htim);

#endif /* ULTRASONIC_H */
