/**
 * dht11.h — KY-015 temperature and humidity sensor.
 *
 * The DHT11 encodes bits as pulse widths measured in microseconds, which is
 * below what HAL_Delay can resolve. This driver instead times the rising edges
 * with a timer in input-capture mode, fed by DMA, so the CPU does no bit-banging
 * and an interrupt arriving mid-transfer cannot corrupt the reading.
 *
 * Measuring only rising edges is what makes this simple: the gap between two of
 * them is the previous bit's high time plus a fixed 50 us low, so a 0 lands near
 * 77 us and a 1 near 120 us — far enough apart to separate with one threshold.
 *
 * The sensor needs roughly 2 seconds between reads. Reading faster returns stale
 * data, so call this at 0.5 Hz or slower.
 */
#ifndef DHT11_H
#define DHT11_H

#include "stm32f4xx_hal.h"

/** Response edge plus one per bit: 1 + 40, and one more to close the last bit. */
#define DHT11_EDGES 42

typedef enum {
    DHT11_OK = 0,
    DHT11_ERR_TIMEOUT,   /**< the sensor never answered, or answered short */
    DHT11_ERR_CHECKSUM   /**< all 40 bits arrived but did not add up       */
} dht11_result_t;

typedef struct {
    int16_t temp_c10;    /**< tenths of a degree C; the sensor resolves 1 C */
    int16_t humidity;    /**< whole percent RH                              */
} dht11_reading_t;

typedef struct {
    /* Filled in by the caller before first use. */
    TIM_HandleTypeDef *htim;       /**< timer in input-capture mode, 1 us tick */
    uint32_t           channel;    /**< e.g. TIM_CHANNEL_1                     */
    GPIO_TypeDef      *port;       /**< e.g. GPIOA                             */
    uint16_t           pin;        /**< e.g. GPIO_PIN_8                        */
    uint8_t            alternate;  /**< e.g. GPIO_AF1_TIM1                     */

    /* Private. Word-wide to match HAL_TIM_IC_Start_DMA's uint32_t* and the
       DMA word data width; the timer only fills the low 16 bits. */
    uint32_t           capture[DHT11_EDGES];
} dht11_t;

/**
 * Perform one full exchange and decode it.
 *
 * @p delay_ms is called twice, for roughly 20 ms and 10 ms. Pass osDelay under
 * FreeRTOS so the task yields; pass HAL_Delay in a bare-metal bring-up sketch.
 * Takes about 30 ms wall-clock either way.
 */
dht11_result_t dht11_read(dht11_t *dev, dht11_reading_t *out,
                          void (*delay_ms)(uint32_t));

#endif /* DHT11_H */
