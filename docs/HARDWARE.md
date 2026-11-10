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

Get each of these working **alone**, printing to the USART2 console, before any
integration:

1. Relay clicking on a timer — proves wiring and polarity.
2. MPU6050 `WHO_AM_I` reading `0x68`, then raw accelerometer values.
3. DHT11 returning a plausible temperature and humidity.
4. USART1 loopback to a USB-serial adapter — proves the link before the ESP32 exists.

Only then wire them together.
