# Hardware

Pin choices follow the conventions already used in Labs 3–7, so the CubeMX setup
from Lab 5 can be the starting point.

## Pin map — STM32 NUCLEO-F411RE

| Function | Peripheral | Pins | Notes |
|---|---|---|---|
| Debug console | `USART2` | PA2 TX / PA3 RX | ST-LINK virtual COM port, 115200 8N1. Never used for the ESP32 link. |
| ESP32 link | `USART1` | PA9 TX / PA10 RX | **Cross** TX↔RX. Both boards are 3.3 V logic — no level shifter. Common ground required. |
| MPU6050 | `I2C1` | PB8 SCL / PB9 SDA | AD0 → GND ⇒ 7-bit address `0x68`; HAL takes the shifted form `0xD0`. The GY-521 module carries its own pull-ups. |
| DHT11 (KY-015) | `TIM1_CH1` | PA8 | Input capture. See note below. |
| Relay (KY-019) | GPIO out | PC0 | Push-pull. Check the module's active level before writing control logic. |
| MPU6050 INT | `EXTI` | PC1 | Optional — data-ready interrupt instead of polling. |
| User LED | GPIO out | PA5 | LD2, handy as a heartbeat indicator. |
| User button | `EXTI13` | PC13 | B1, active low. Useful as a local relay override. |

## Wiring — where those pins are on the board

The firmware names MCU pins (PB8, PA8). The board's silkscreen names Arduino
header positions (D15, D7). This is the translation.

### MPU6050 (GY-521) — I2C

| Module | Nucleo | Header |
|---|---|---|
| VCC | **5V** | CN6 power |
| GND | GND | CN6 power |
| SCL | PB8 = **D15** | CN5, top right |
| SDA | PB9 = **D14** | CN5, top right |
| AD0 | **GND** | sets the address to 0x68 |
| XDA, XCL, INT | leave unconnected | INT is optional, PC1 = A4 |

5 V, not 3.3 V: the GY-521 carries its own regulator and the level shifting
expects to be fed 5 V. AD0 floating is the usual reason `WHO_AM_I` comes back
wrong — tie it down.

### DHT11 (KY-015) — one-wire

The module has three pins. The middle one is always power; the outer two are
marked `S` and `-`.

| Module | Nucleo | Header |
|---|---|---|
| S (signal) | PA8 = **D7** | CN9, lower right |
| middle (VCC) | **3V3** | CN6 power |
| − (GND) | GND | CN6 power |

Power it from 3V3 rather than 5V. The sensor runs on either, but its data line
idles at whatever it is powered from, and PA8 is a 3.3 V pin. The module already
has the pull-up resistor it needs.

### KY-019 relay

| Module | Nucleo | Header |
|---|---|---|
| S (signal) | PC0 = **A5** | CN8, analog side |
| middle (VCC) | **5V** | CN6 power |
| − (GND) | GND | CN6 power |

The coil needs 5 V and draws around 70 mA — do not feed it from 3V3.

One caveat worth knowing before you debug it: the KY-019 is designed around 5 V
logic, and PC0 drives 3.3 V. It usually switches anyway, but if the relay stays
silent while the pin is measurably high, that is why, not your code. A small
NPN transistor or a logic-level MOSFET between PC0 and the module's S pin fixes
it.

### ESP32-S3

| ESP32 | | Nucleo | Header |
|---|---|---|---|
| GPIO18 (its RX) | ← | PA9 = **D8** | CN5 |
| GPIO17 (its TX) | → | PA10 = **D2** | CN9 |
| GND | — | GND | CN6 |

**Cross them**: the STM32's transmit goes to the ESP32's receive. Straight-through
is the most common wiring mistake here and produces exactly nothing.

Do **not** use D0/D1 for this. On a Nucleo those are PA3/PA2, wired to the
ST-LINK virtual COM port — that is your debug console, and borrowing it breaks
both.

### The rule that catches people out

**Every ground must be connected**: Nucleo, MPU6050, DHT11, relay, ESP32. Two
boards talking over UART with no shared ground will produce framing errors
forever, and nothing on either board will look wrong.

There are two GND pins on CN6 and more on the Morpho headers; a breadboard
ground rail is the tidy way to do it.

## Notes per device

### MPU6050 (GY-521)

- Module has an onboard regulator; powering from the Nucleo's **5 V** pin is fine
  and is what the onboard level shifting expects. VCC → 5 V, GND → GND.
- `WHO_AM_I` (register `0x75`) must read back `0x68`. If it does not, the wiring or
  the address is wrong — fix that before writing any more driver code.
- Wake it up first: register `0x6B` (`PWR_MGMT_1`) resets to sleep mode.
- Sample at 100 Hz. Derive pitch/roll with `atan2` from the accelerometer, and a
  vibration magnitude from `|a| − 1 g`.

### DHT11 (KY-015)

- **The single biggest time sink in this project.** Budget a full session.
- Its protocol is a sequence of pulses measured in microseconds. `HAL_Delay` has
  1 ms resolution and is useless here — use TIM1 input capture, which is both more
  robust than bit-banging and reuses what Lab 3 and Lab 7 already taught.
- Hard limit: one read per ~2 seconds. Reading faster returns stale or garbage data.
- Resolution is 1 °C and 1 %RH. Do not present more precision than that in the UI.
- The module includes the required pull-up resistor.

### KY-019 relay

- Coil draws roughly 70 mA. Do **not** run it from the Nucleo's 3.3 V rail. Use the
  5 V pin, or better, a separate supply with grounds tied together.
- **Active level varies by batch** — some modules switch on a LOW input, others on
  HIGH. Verify with a multimeter and a manual GPIO toggle before building logic
  around it, or the control polarity will be inverted everywhere.
- The module already has a flyback diode and transistor driver on board.

## Power and safety

Switch a **12 V LED strip or a small DC fan** for the demo.

Do not switch mains through this relay. The module is rated for it, but a
breadboard, jumper wires and an unenclosed board are not an acceptable way to carry
mains voltage, and it is not worth the risk for a class demonstration.

Tie all grounds together: STM32, ESP32, relay supply. A floating ground between the
two boards is the usual cause of a UART link that produces nothing but framing errors.

## Bring-up order

`DEBUG_ECHO` in `app.c` is set to 1, so every frame is echoed to the USART2
console as well as the link. Without it the console shows the banner and then
nothing — the telemetry goes out USART1 to the ESP32, which during bring-up is
indistinguishable from everything being broken. Set it to 0 for the final build.

Get each of these working **alone**, printing to the USART2 console, before any
integration:

1. Relay clicking on a timer — proves wiring and polarity.
2. MPU6050 `WHO_AM_I` reading `0x68`, then raw accelerometer values.
3. DHT11 returning a plausible temperature and humidity.
4. USART1 loopback to a USB-serial adapter — proves the link before the ESP32 exists.

Only then wire them together.
