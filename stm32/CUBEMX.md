# CubeMX walkthrough

Creating the project from scratch, click by click. Twenty minutes the first time.

Clock settings match what every lab this term used — **84 MHz**, not the F411's
100 MHz maximum. Staying on the known-good tree is worth more than the extra
16 MHz, and it means the TIM1 prescaler below is 83 rather than 99.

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
(The Nucleo has no crystal; the ST-LINK feeds it an 8 MHz square wave.)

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

**TIM1 lives on APB2**, so its clock is 84 MHz. That is what makes the prescaler
below come out at 83.

---

## 3. Peripherals

### USART1 — the ESP32 link
**Connectivity → USART1** → Mode: **Asynchronous**.

- *Parameter Settings*: 115200 Bits/s, 8 bits, None, 1 stop, Receive and Transmit
- Confirm the pins landed on **PA9 (TX) / PA10 (RX)**. If CubeMX chose PB6/PB7,
  click PA9 in the pinout and pick `USART1_TX`, then PA10 → `USART1_RX`.
- *DMA Settings* → **Add** → `USART1_RX`:

  | | |
  |---|---|
  | Direction | Peripheral To Memory |
  | Mode | **Normal** |
  | Priority | Low |
  | Peripheral data width | Byte |
  | Memory data width | Byte, **Increment Address ticked** |

  Normal, not Circular — `app.c` restarts reception from the callback, which is
  the Normal-mode pattern.
- *NVIC Settings* → tick **USART1 global interrupt**. Without it the idle-line
  event never fires and you receive nothing.

### USART2 — the console
Already configured by the default init. Leave it at 115200. It is the ST-LINK
virtual COM port and is never the ESP32 link.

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

  84 MHz ÷ (83+1) = **1 MHz → one tick per microsecond**, which is what the
  decoder assumes. Change the clock tree and you must change this with it.

- *DMA Settings* → **Add** → `TIM1_CH1`:

  | | |
  |---|---|
  | Direction | Peripheral To Memory |
  | Mode | Normal |
  | Peripheral data width | **Word** |
  | Memory data width | **Word**, Increment Address ticked |

  Word, not Half Word. `HAL_TIM_IC_Start_DMA` takes a `uint32_t *` and the
  driver's buffer is `uint32_t`. A width mismatch here does not fail loudly — it
  quietly writes past the buffer.

### GPIO — the relay
Click **PC0** in the pinout → `GPIO_Output`.
**System Core → GPIO → PC0**: Output Push Pull, No pull-up/pull-down, Low speed,
initial level **Low**. Give it the User Label `RELAY`.

---

## 4. FreeRTOS

**Middleware and Software Packs → FREERTOS** → Interface: **CMSIS_V2**.

*Config parameters* → **TOTAL_HEAP_SIZE**: `15360`.

The default is 3072 bytes. Five tasks at 2 KB of stack each plus the queues do
not fit, and the failure is silent — `osThreadNew` returns NULL and the task
simply never runs.

Leave the generated `defaultTask` alone; it does nothing and costs little.

---

## 5. Generate

**Project Manager → Code Generator**:

- ☑ Generate peripheral initialization as a pair of `.c`/`.h` files per peripheral
- ☑ Keep User Code when re-generating

**Project Manager → Project**: Minimum Heap `0x200`, Minimum Stack `0x400`.

Then the **Device Configuration Tool Code Generation** button (the gear icon), or
`Ctrl/Cmd+S`.

---

## 6. Add the firmware

Copy from this repository into the generated project:

```
stm32/Core/Inc/*.h   →   EquipmentMonitor/Core/Inc/
stm32/Core/Src/*.c   →   EquipmentMonitor/Core/Src/
```

CubeIDE compiles everything under `Core/Src` automatically.

Then three edits, all inside `USER CODE` blocks so regeneration preserves them:

**`Core/Src/main.c`**, with the other includes:
```c
/* USER CODE BEGIN Includes */
#include "app.h"
/* USER CODE END Includes */
```

**`Core/Src/main.c`**, in the user functions block near the end:
```c
/* USER CODE BEGIN 4 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    app_uart_rx_event(huart, Size);
}
/* USER CODE END 4 */
```

**Where the tasks get created** depends on which layout CubeMX gives you.
Recent versions put the RTOS startup inline in `main.c`; older ones generate an
`MX_FREERTOS_Init` in `freertos.c`. Look for whichever you have:

`Core/Src/main.c`, between `osKernelInitialize()` and `osKernelStart()`:
```c
/* USER CODE BEGIN RTOS_THREADS */
app_create_tasks();
/* USER CODE END RTOS_THREADS */
```

or, if your project has `freertos.c` with an `MX_FREERTOS_Init`:
```c
/* USER CODE BEGIN Init */
app_create_tasks();
/* USER CODE END Init */
```

Build with the hammer icon. It should compile clean.

---

## Shortcut: skip steps 1-5 entirely

`stm32/EquipmentMonitor.ioc` in this repository is the finished configuration.
Open it in STM32CubeIDE (**File → Open Projects from File System**, or just
double-click it) and generate — you get the same project without clicking
through any of the above.

It has been verified end to end: generated headlessly, the firmware copied in,
and compiled with `arm-none-eabi-gcc` to **0 errors, 0 warnings**.

To regenerate from a terminal:

```bash
cd /Applications/STMicroelectronics/STM32CubeMX.app/Contents/Resources
./jre/Contents/Home/bin/java -jar STM32CubeMX -q script.txt
```

where `script.txt` holds `config load`, `project name`, `project path`,
`project toolchain STM32CubeIDE`, `project generate`, `exit`.

Call the bundled JRE directly as shown. The `STM32CubeMX` launcher binary next
to it silently drops its arguments, so it opens the GUI and sits there waiting
instead of running your script — which looks exactly like a hang.

The walkthrough above is still worth reading once: it is the checklist for
verifying a project, and the troubleshooting table at the end is where you will
end up when something misbehaves on the bench.

---

## 7. First run

Open a serial terminal on the ST-LINK port at 115200. On reset you should see:

```
--- smart equipment monitor 0.1.0 ---
```

Then bring each device up **alone** before trusting the whole thing:

| Check | Means |
|---|---|
| `MPU6050 init failed` absent from the console | WHO_AM_I read back 0x68 — I2C wiring and address are right |
| Relay clicks when `control` drives it | polarity and wiring are right |
| Temperature in the `D` frames is plausible | DHT11 timing is right |
| `D` frames appear on USART1 | the uplink works, with or without an ESP32 |

---

## Troubleshooting

| Symptom | Cause |
|---|---|
| Hangs after a few minutes, no pattern | SYS Timebase still on SysTick — set it to TIM11 |
| Nothing runs, no console output | FreeRTOS heap too small; raise `TOTAL_HEAP_SIZE` |
| `MPU6050 init failed` | AD0 not grounded (wrong address), SDA/SCL swapped, or no power |
| DHT11 always times out | TIM1 prescaler wrong for your clock tree, or PA8 not on TIM1_CH1 |
| DHT11 returns checksum errors only | prescaler close but not exact — recheck APB2 timer clock |
| Relay inverted | your KY-019 is active-low; set `RELAY_ACTIVE_LOW` to 1 in `app.c` |
| ESP32 receives nothing | TX/RX not crossed, or grounds not tied |
| Received frames always rejected | baud mismatch, or USART1 global interrupt not enabled |
