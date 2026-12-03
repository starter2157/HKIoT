/**
 * servo.c — see servo.h.
 */
#include "servo.h"

HAL_StatusTypeDef servo_start(TIM_HandleTypeDef *htim, uint32_t channel)
{
    return HAL_TIM_PWM_Start(htim, channel);
}

void servo_write(TIM_HandleTypeDef *htim, uint32_t channel, uint8_t deg)
{
    uint32_t us;

    if (deg > 180u) {
        deg = 180u;
    }
    us = SERVO_MIN_US + (uint32_t)deg * (SERVO_MAX_US - SERVO_MIN_US) / 180u;
    __HAL_TIM_SET_COMPARE(htim, channel, us);
}
