# STM32 firmware

STM32CubeIDE project for the NUCLEO-F411RE. Commit the `.ioc` — regenerating from
it is how everyone else gets the same pin configuration.

## Setup

Start from the Lab 5 CubeMX configuration; it already has `USART1`, `USART2` and
`I2C1` on the pins this project uses. Add:

- `TIM1_CH1` on PA8 — input capture, for the DHT11
- `PC0` as GPIO output — relay
- FreeRTOS (CMSIS-V2), as in Lab 6

Pin map: [../docs/HARDWARE.md](../docs/HARDWARE.md)

## Task layout

| Task | Rate | Job |
|---|---|---|
| `tEnv` | 0.5 Hz | read DHT11, median-filter |
| `tMotion` | 100 Hz | read MPU6050, compute pitch/roll/vibration, EMA |
| `tControl` | 10 Hz | fuse, run the alarm state machine, drive the relay |
| `tUplink` | 1 Hz | format a `D` frame, write to USART1 |
| `tDownlink` | event | USART1 idle+DMA receive, parse `C` frames |

Pass data between tasks with **queues, not shared globals** — the Lab 6 Task 4
pattern. One task owns each device; everyone else posts messages to it.

## Build

Import into STM32CubeIDE, build, flash over ST-LINK. Console on USART2 at 115200
through the virtual COM port.
