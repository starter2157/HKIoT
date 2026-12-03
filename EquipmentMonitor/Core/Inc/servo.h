/**
 * servo.h — hobby servos (SG90) on a 50 Hz timer PWM channel.
 *
 * The timer runs a 1 us tick over a 20 ms period (TIM3: prescaler 83, period
 * 19999 on the 84 MHz APB1 timer clock), so the compare value is simply the
 * pulse width in microseconds.
 */
#ifndef SERVO_H
#define SERVO_H

#include "stm32f4xx_hal.h"

/* Pulse widths spanning the SG90's travel. */
#define SERVO_MIN_US  500u
#define SERVO_MAX_US  2500u

/** Start PWM output on one channel. */
HAL_StatusTypeDef servo_start(TIM_HandleTypeDef *htim, uint32_t channel);

/** Move to @p deg, 0-180; anything larger is clamped. */
void servo_write(TIM_HandleTypeDef *htim, uint32_t channel, uint8_t deg);

#endif /* SERVO_H */
