/**
 * ldr.h — light level from a bare LDR in a divider with 10 kOhm to ground.
 *
 * 3V3 -- LDR -- ADC pin -- 10k -- GND: more light lowers the LDR's resistance
 * and raises the voltage, so brighter reads higher.
 */
#ifndef LDR_H
#define LDR_H

#include "stm32f4xx_hal.h"

/** One conversion, scaled to 0-100 %, or -1 if the ADC did not respond. */
int16_t ldr_read_percent(ADC_HandleTypeDef *hadc);

#endif /* LDR_H */
