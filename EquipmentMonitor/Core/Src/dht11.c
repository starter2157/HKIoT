/**
 * dht11.c — see dht11.h.
 */
#include "dht11.h"

#include <string.h>

/* Start pulse: the datasheet asks for at least 18 ms; 20 gives margin. */
#define START_PULSE_MS      20u

/* 40 bits at 70-120 us each, plus the 160 us response, is under 6 ms. */
#define CAPTURE_WINDOW_MS   10u

/**
 * Microseconds between rising edges. A 0 bit gives 27 + 50 = 77 us and a 1 bit
 * gives 70 + 50 = 120 us, so the midpoint separates them with wide margins on
 * both sides.
 */
#define BIT_THRESHOLD_US    100u

static void pin_as_output(dht11_t *dev)
{
    GPIO_InitTypeDef cfg = {0};

    cfg.Pin   = dev->pin;
    cfg.Mode  = GPIO_MODE_OUTPUT_PP;
    cfg.Pull  = GPIO_NOPULL;
    cfg.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(dev->port, &cfg);
}

static void pin_as_timer_input(dht11_t *dev)
{
    GPIO_InitTypeDef cfg = {0};

    cfg.Pin       = dev->pin;
    cfg.Mode      = GPIO_MODE_AF_PP;
    cfg.Pull      = GPIO_PULLUP;
    cfg.Speed     = GPIO_SPEED_FREQ_HIGH;
    cfg.Alternate = dev->alternate;
    HAL_GPIO_Init(dev->port, &cfg);
}

/** Turn 40 captured edges into 5 bytes, MSB first as the sensor sends them. */
static void edges_to_bytes(const uint32_t *capture, uint8_t *bytes)
{
    memset(bytes, 0, 5);

    for (int bit = 0; bit < 40; bit++) {
        /* capture[0] is the response pulse; bit n closes between the
           edges at n+1 and n+2. uint16 subtraction wraps correctly. */
        /* Narrowing to 16 bits makes the timer's wraparound fall out of the
           subtraction for free. */
        uint16_t width = (uint16_t)(capture[bit + 2] - capture[bit + 1]);

        if (width > BIT_THRESHOLD_US) {
            bytes[bit / 8] |= (uint8_t)(0x80u >> (bit % 8));
        }
    }
}

dht11_result_t dht11_read(dht11_t *dev, dht11_reading_t *out,
                          void (*delay_ms)(uint32_t))
{
    uint8_t  bytes[5];
    uint32_t remaining;

    /* 1. Hold the line low long enough for the sensor to notice. */
    pin_as_output(dev);
    HAL_GPIO_WritePin(dev->port, dev->pin, GPIO_PIN_RESET);
    delay_ms(START_PULSE_MS);

    /* 2. Release it and hand the pin to the timer. The external pull-up takes
          the line high; the sensor answers within 40 us. */
    memset(dev->capture, 0, sizeof(dev->capture));
    pin_as_timer_input(dev);

    __HAL_TIM_SET_COUNTER(dev->htim, 0);
    if (HAL_TIM_IC_Start_DMA(dev->htim, dev->channel,
                             dev->capture, DHT11_EDGES) != HAL_OK) {
        HAL_TIM_IC_Stop_DMA(dev->htim, dev->channel);
        return DHT11_ERR_TIMEOUT;
    }

    /* 3. The whole exchange fits inside the window; no need to poll. */
    delay_ms(CAPTURE_WINDOW_MS);

    remaining = __HAL_DMA_GET_COUNTER(dev->htim->hdma[TIM_DMA_ID_CC1]);
    HAL_TIM_IC_Stop_DMA(dev->htim, dev->channel);

    /* Leave the pin high so the line idles correctly between reads. */
    pin_as_output(dev);
    HAL_GPIO_WritePin(dev->port, dev->pin, GPIO_PIN_SET);

    if (remaining != 0) {
        /* Fewer edges than expected: nothing answered, or the exchange was cut
           short. Either way the frame is unusable. */
        return DHT11_ERR_TIMEOUT;
    }

    edges_to_bytes(dev->capture, bytes);

    /* The sensor's own check: the first four bytes must sum to the fifth. */
    if ((uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]) != bytes[4]) {
        return DHT11_ERR_CHECKSUM;
    }

    /* bytes: humidity integer, humidity decimal, temp integer, temp decimal.
       The DHT11 resolves whole units only and leaves the decimals at zero, so
       they are deliberately not used here. */
    out->humidity = (int16_t)bytes[0];
    out->temp_c10 = (int16_t)((int16_t)bytes[2] * 10);

    return DHT11_OK;
}
