# Creating the STM32 project in CubeMX

Click by click, from an empty workspace. Twenty minutes the first time.

The clock settings here are **84 MHz**, the same tree every lab this term used,
rather than the F411's 100 MHz maximum. Staying on a known-good configuration is
worth more than the extra 16 MHz — and it is what makes the TIM1 prescaler below
come out at 83.

---

## 1. Create the project

**File → New → STM32 Project** → the **Board Selector** tab → search
`NUCLEO-F411RE` → select it → **Next**.

- Project name: `EquipmentMonitor`
- Targeted Language: **C**
- Targeted Binary Type: **Executable**
- Targeted Project Type: **STM32Cube**

**Finish.** When asked *"Initialize all peripherals with their default Mode?"*
answer **Yes** — that gives you USART2 on PA2/PA3, LD2 on PA5 and B1 on PC13
already wired, which is three things you do not have to do by hand.

The `.ioc` opens automatically. Everything below happens in it.

---

## 2. System core

### RCC
**System Core → RCC** → High Speed Clock (HSE): **BYPASS Clock Source**.

The Nucleo has no crystal of its own; the ST-LINK chip feeds the MCU an 8 MHz
square wave, which is a clock *source*, not an oscillator to drive.

### SYS — the one everybody gets wrong
**System Core → SYS** → Timebase Source: **TIM11**.

FreeRTOS takes SysTick for itself. If HAL is still on SysTick the two fight, and
the symptom is a board that hangs at a random point minutes later — which you
will spend an evening chasing. CubeMX raises a warning about this once FreeRTOS
is enabled; the warning is correct.

### Clock Configuration tab
Set **HCLK** to `84` and press Enter — CubeMX solves the rest. Confirm:

| Field | Value |
|---|---|
| Input frequency | 8 MHz |
| PLL Source Mux | HSE |
| /M | 8 |
| ×N | 84 |
| /P | 2 |
| System Clock Mux | PLLCLK |
| HCLK | 84 MHz |
| APB1 prescaler | /2 → 42 MHz, **APB1 timer clocks 84 MHz** |
| APB2 prescaler | /1 → 84 MHz, **APB2 timer clocks 84 MHz** |

**TIM1 lives on APB2**, so its clock is 84 MHz. Remember that for step 3.

---

## 3. Peripherals

### USART1 — the ESP32 link
**Connectivity → USART1** → Mode: **Asynchronous**.

- *Parameter Settings*: 115200 Bits/s, 8 bits, None, 1 stop, Receive and Transmit
- Confirm the pins landed on **PA9 (TX) / PA10 (RX)**. If CubeMX chose PB6/PB7,
  click PA9 in the pinout view and pick `USART1_TX`, then PA10 → `USART1_RX`.
- *DMA Settings* → **Add** → `USART1_RX`:

  | | |
  |---|---|
  | Direction | Peripheral To Memory |
  | Mode | **Normal** |
  | Priority | Low |
  | Peripheral data width | Byte |
  | Memory data width | Byte, **Increment Address ticked** |

  Normal rather than Circular, if you restart reception from the receive
  callback. Circular suits a driver that never stops the stream; pick one and
  write the firmware to match.
- *NVIC Settings* → tick **USART1 global interrupt**. Without it the idle-line
  event never fires and you receive nothing at all.

### USART2 — the console
Already configured by the default init. Leave it at 115200. It is the ST-LINK
virtual COM port, and it is never the ESP32 link.

### I2C1 — the MPU6050
**Connectivity → I2C1** → Mode: **I2C**.

- Default pins are PB6/PB7. Change them: click **PB8** → `I2C1_SCL`, **PB9** →
  `I2C1_SDA`.
- *Parameter Settings*: I2C Speed Mode **Fast Mode**, Clock Speed `400000`.

### TIM1 — the DHT11 decoder
**Timers → TIM1**:

- Clock Source: **Internal Clock**
- Channel1: **Input Capture direct mode** (this assigns PA8)
- *Parameter Settings*:

  | | |
  |---|---|
  | Prescaler | **83** |
  | Counter Period | **65535** |
  | Input Capture Channel 1 polarity | **Rising Edge** |
  | IC Selection | Direct |
  | Prescaler Division Ratio | No division |
  | Input Filter | 0 |

  84 MHz ÷ (83 + 1) = **1 MHz → one tick per microsecond**. The DHT11's bits are
  distinguished by pulse widths of roughly 77 µs and 120 µs, so a 1 µs tick
  separates them with room to spare. Change the clock tree and you must change
  this prescaler with it.

- *DMA Settings* → **Add** → `TIM1_CH1`:

  | | |
  |---|---|
  | Direction | Peripheral To Memory |
  | Mode | Normal |
  | Peripheral data width | **Word** |
  | Memory data width | **Word**, Increment Address ticked |

  Word, not Half Word: `HAL_TIM_IC_Start_DMA` takes a `uint32_t *`, so your
  capture buffer should be `uint32_t` and the DMA widths should agree with it.
  A mismatch here does not fail loudly — it quietly writes past the buffer.

### GPIO — the relay
Click **PC0** in the pinout → `GPIO_Output`.
**System Core → GPIO → PC0**: Output Push Pull, No pull-up/pull-down, Low speed,
initial level **Low**. Give it the User Label `RELAY`.

---

## 4. FreeRTOS

**Middleware and Software Packs → FREERTOS** → Interface: **CMSIS_V2**.

*Config parameters* → **TOTAL_HEAP_SIZE**: `15360`.

The default is 3072 bytes. Five tasks with 2 KB stacks plus a handful of queues
do not fit, and the failure is silent — `osThreadNew` returns NULL and the task
simply never runs. If a task mysteriously does nothing, suspect this first.

---

## 5. Generate

**Project Manager → Code Generator**:

- ☑ Generate peripheral initialization as a pair of `.c`/`.h` files per peripheral
- ☑ Keep User Code when re-generating

**Project Manager → Project**: Minimum Heap `0x200`, Minimum Stack `0x400`.

Then the **Device Configuration Tool Code Generation** button (the gear icon), or
`Ctrl/Cmd+S`.

---

## 6. Where your own code goes

Put your sources in `Core/Inc` and `Core/Src`; CubeIDE compiles everything under
`Core/Src` automatically. Call into them from inside `USER CODE` blocks, which
regeneration preserves — anything outside those markers is overwritten the next
time you touch the `.ioc`.

The three hooks you will need:

**`Core/Src/main.c`**, with the other includes:
```c
/* USER CODE BEGIN Includes */
#include "app.h"
/* USER CODE END Includes */
```

**`Core/Src/main.c`**, in the user functions block near the end, so DMA receive
events reach your code:
```c
/* USER CODE BEGIN 4 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  app_uart_rx_event(huart, Size);
}
/* USER CODE END 4 */
```

**Creating your tasks** — the location depends on which layout CubeMX gives you,
and both are in the wild:

Recent versions put the RTOS startup inline in `main.c`. Look between
`osKernelInitialize()` and `osKernelStart()`:
```c
/* USER CODE BEGIN RTOS_THREADS */
app_create_tasks();
/* USER CODE END RTOS_THREADS */
```

Older versions generate an `MX_FREERTOS_Init` in `Core/Src/freertos.c`:
```c
/* USER CODE BEGIN Init */
app_create_tasks();
/* USER CODE END Init */
```

Check which one your project has before hunting for a marker that isn't there.

---

## 7. First run

Open a serial terminal on the ST-LINK port at 115200, then bring each device up
**alone** before wiring the whole thing together:

| Check | Proves |
|---|---|
| MPU6050 `WHO_AM_I` (register `0x75`) reads `0x68` | I2C wiring and address are right |
| Relay clicks on a timer | wiring and polarity are right |
| A plausible room temperature from the DHT11 | your capture timing is right |
| Frames leaving USART1 | the uplink works, with or without an ESP32 attached |

Only then connect them to each other.

---

## Troubleshooting

| Symptom | Cause |
|---|---|
| Hangs after a few minutes, no pattern | SYS Timebase still on SysTick — set it to TIM11 |
| Nothing runs, no console output | FreeRTOS heap too small; raise `TOTAL_HEAP_SIZE` |
| MPU6050 never answers | AD0 not grounded (wrong address), SDA/SCL swapped, or no power |
| DHT11 always times out | TIM1 prescaler wrong for your clock tree, or PA8 not mapped to TIM1_CH1 |
| DHT11 returns checksum errors only | prescaler close but not exact — recheck the APB2 timer clock |
| Relay inverted | KY-019 batches differ; some switch on a LOW input |
| ESP32 receives nothing | TX/RX not crossed, or grounds not tied together |
| Received frames always rejected | baud mismatch, or USART1 global interrupt not enabled |

---

## A note on headless generation

If you ever want to generate a project from a script, call the bundled JRE
directly:

```bash
cd /Applications/STMicroelectronics/STM32CubeMX.app/Contents/Resources
./jre/Contents/Home/bin/java -jar STM32CubeMX -q script.txt
```

The `STM32CubeMX` launcher binary sitting next to it silently drops its
command-line arguments, so it opens the GUI and waits for a human instead of
running your script — which looks exactly like a hang.
