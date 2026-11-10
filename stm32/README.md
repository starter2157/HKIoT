# STM32 firmware

NUCLEO-F411RE. Reads the MPU6050 and DHT11, decides locally, drives the relay,
and talks to the ESP32-S3 over USART1 using [the protocol](../docs/PROTOCOL.md).

## Source layout

```
Core/Inc/   Core/Src/
  proto.*     frame encode/decode        no HAL — unit-tested on the host
  control.*   alarm + relay policy       no HAL — unit-tested on the host
  mpu6050.*   I2C driver
  dht11.*     input-capture driver
  app.*       queues and FreeRTOS tasks
```

`proto` and `control` carry no HAL or FreeRTOS includes on purpose. That is what
lets `make -C ../tests` compile them on a laptop and check the frame format and
the state machine in milliseconds, instead of discovering a sign error on the
bench at 2 a.m. The two drivers can only be verified on hardware.

## CubeMX configuration

Start from the Lab 5 `.ioc` — USART1, USART2 and I2C1 are already on the right
pins. Then:

**System**
- `SYS` → Timebase Source: **TIM11**, not SysTick.
  FreeRTOS takes SysTick for itself; leaving HAL on it causes hangs that look
  like random lockups. CubeMX warns about this and the warning is correct.
- `RCC` → HSE **BYPASS**, PLL to **84 MHz** (APB1 42 MHz, APB2 84 MHz) — the
  same tree every lab this term used.

**Peripherals**
| | Setting |
|---|---|
| `USART2` | async, 115200 8N1 — console on PA2/PA3 |
| `USART1` | async, 115200 8N1 on PA9/PA10; **DMA for RX**; global interrupt enabled |
| `I2C1` | Fast Mode, 400 kHz, PB8/PB9 |
| `TIM1` | Channel 1 → **Input Capture direct mode**, rising edge; Prescaler **83**, Counter Period **65535**; **DMA request for TIM1_CH1**, Word data width both sides |
| `PC0` | GPIO_Output, push-pull, low — relay |
| `PA8` | left to the driver; it switches the pin between output and TIM1_CH1 at runtime |

Prescaler 83 on the 84 MHz APB2 timer clock gives a **1 µs tick**, which is what
the DHT11 decoder assumes. If you change the clock tree, change this with it.

Step-by-step, click by click: [CUBEMX.md](CUBEMX.md).

**FreeRTOS**
- Interface: **CMSIS_V2**
- `TOTAL_HEAP_SIZE`: **15360** bytes or more.
  Five tasks at 2 KB each plus the queues will not fit in the 3072-byte default,
  and the failure mode is `osThreadNew` quietly returning NULL.

## Wiring into the generated code

Three edits, all inside `USER CODE` blocks so regenerating from the `.ioc`
preserves them.

`Core/Src/freertos.c`, in `MX_FREERTOS_Init`:

```c
/* USER CODE BEGIN Init */
app_create_tasks();
/* USER CODE END Init */
```

`Core/Src/main.c`, with the other includes:

```c
/* USER CODE BEGIN Includes */
#include "app.h"
/* USER CODE END Includes */
```

`Core/Src/main.c`, in the user functions block:

```c
/* USER CODE BEGIN 4 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    app_uart_rx_event(huart, Size);
}
/* USER CODE END 4 */
```

The default task CubeMX generates can be deleted or left alone; it does nothing.

## Tasks

| Task | Priority | Rate | Owns |
|---|---|---|---|
| `motion` | above normal | 100 Hz | the MPU6050 |
| `env` | low | 0.5 Hz | the DHT11 |
| `control` | normal | 10 Hz | the control state and the relay |
| `uplink` | normal | 1 Hz | USART1's transmitter |
| `downlink` | normal | on receipt | parsing received lines |

Each device has exactly one owner and data moves through queues, so there is no
mutex anywhere. The single-slot queues hold the newest sample rather than a
backlog — a reader that falls behind gets current data, not a queue of history.

Parsing never happens in interrupt context: the UART callback accumulates
characters and posts whole lines, and `downlink` does the work.

## Two things that will bite

**Relay polarity.** `RELAY_ACTIVE_LOW` in `app.c` is set to 0. Some KY-019
batches switch on a LOW input instead. Check yours before believing any
behaviour you see.

**Floating-point printf.** The protocol layer formats fixed-point integers by
hand for exactly this reason — newlib-nano's `printf` prints nothing for `%f`
unless the project is linked with `-u _printf_float`. Keep floats out of format
strings and the problem never arises.

## Bring-up order

Get each working alone, printing to USART2, before integrating:

1. Relay clicking on a timer — proves wiring and polarity.
2. `mpu6050_init` returning `HAL_OK` — means WHO_AM_I read back 0x68.
3. `dht11_read` returning `DHT11_OK` with a plausible room temperature.
4. USART1 to a USB-serial adapter — paste a `C` frame from the protocol doc.

## Tests

```bash
make -C ../tests
```

58 checks across the frame format and the control logic. Run them before every
commit that touches `proto.c` or `control.c`.
