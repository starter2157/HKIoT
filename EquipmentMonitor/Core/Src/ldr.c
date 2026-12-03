/**
 * ldr.c — see ldr.h.
 */
#include "ldr.h"

#define ADC_FULL_SCALE  4095u   /* 12-bit */
#define ADC_TIMEOUT_MS  10u

int16_t ldr_read_percent(ADC_HandleTypeDef *hadc)
{
    uint32_t raw;

    if (HAL_ADC_Start(hadc) != HAL_OK) {
        return -1;
    }
    if (HAL_ADC_PollForConversion(hadc, ADC_TIMEOUT_MS) != HAL_OK) {
        HAL_ADC_Stop(hadc);
        return -1;
    }
    raw = HAL_ADC_GetValue(hadc);
    HAL_ADC_Stop(hadc);

    return (int16_t)(raw * 100u / ADC_FULL_SCALE);
}
