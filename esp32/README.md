# ESP32-S3 bridge

Transport only. It verifies a frame from the STM32, turns `key=value` into JSON,
publishes it to NETPIE, and translates inbound MQTT commands back into frames.
It holds no application state and makes no decisions — that all lives on the
STM32, which is why the relay keeps behaving correctly when this board drops off
the network.

## Files

```
esp32.ino        WiFi, MQTT, and the bridging loop
frame.h/.cpp     the serial framing from ../docs/PROTOCOL.md
config.h.example credentials template
platformio.ini   PlatformIO build; Arduino IDE works too
```

## Setup

1. Copy the credentials template and fill it in:

   ```bash
   cp config.h.example config.h
   ```

   `config.h` is gitignored. Never commit real keys.

2. Create a device on [netpie.io](https://netpie.io) and copy its Client ID,
   Token and Secret into `config.h`.

3. Build with PlatformIO (`pio run -t upload`), or open `esp32.ino` in the
   Arduino IDE — it compiles `frame.cpp` from the same folder automatically.
   Install **PubSubClient** and **ArduinoJson 7** from the library manager.

## Wiring

| ESP32-S3 | | STM32 |
|---|---|---|
| GPIO18 (RX) | ← | PA9, USART1 TX |
| GPIO17 (TX) | → | PA10, USART1 RX |
| GND | — | GND |

Both are 3.3 V logic, so no level shifter. The ground connection is not
optional — without it you get framing errors and nothing else. The pins are set
at the top of `esp32.ino`; any free GPIO works.

## Topics

| Direction | Topic | Payload |
|---|---|---|
| publish | `@msg/data` | `{"type":"D","st":"LOCKED","parcel":1,...}`, `{"type":"E","ev":"delivered"}` |
| subscribe | `@msg/cmd` | `{"unlock":1}`, `{"lock":1}`, `{"silence":1}`, `{"ldr_th":45}`, `{"cal":1}` |

Telemetry goes to a **Message API** topic, not the device shadow. NETPIE's free
tier allows 500,000 shadow writes a month — at 1 Hz that is spent in under six
days, and the dashboard simply stops updating with no error anywhere. Real-time
messages allow 9,000,000, which 1 Hz fits inside comfortably.

Both devices must be in the **same NETPIE Group** — being in the same project
is not enough. In the portal: **Group → Create**, open the group, **Manage
Device**, move both devices across, **SAVE**, then reconnect both. Without
this, each side connects happily and `@msg` traffic silently goes nowhere.

The translation both ways is **generic** — it walks whatever fields are present
rather than matching a fixed list. A new field in the protocol reaches the
dashboard without touching this code, and an unknown key in a command is simply
ignored by the STM32.

## Behaviour worth knowing

**Reconnection never blocks.** WiFi and MQTT are retried from `loop()` with
exponential backoff from 1 s to 30 s. A blocking reconnect would stall the
serial read while the STM32 keeps transmitting, losing a second of data every
time the access point hiccups.

**Bad frames are dropped silently** and logged to the USB console. The sender
repeats itself within the second, so there is nothing worth recovering.

## Testing without hardware

`make -C ../tests` compiles `frame.cpp` against the STM32's `proto.c` and feeds
each one's output to the other — 52 checks that the two implementations of the
protocol agree on framing, checksums, field parsing and corruption rejection.

**This stays red until the STM32 side exists.** `proto.c` has not been written
yet (see `docs/SETUP.md`), so the interop test has nothing to compare against.
When it passes, the two halves provably agree — which is the failure mode worth
guarding against here: two correct-looking implementations of one document that
differ in a single detail, discovered only once the boards are wired together.

## Testing against a real STM32, without the dashboard

Open the USB serial console at 115200. Every verified frame is logged. To test
the downlink without NETPIE, publish to `@msg/cmd` from any MQTT client, or send
a frame straight down the UART from a USB-serial adapter:

```
#C,unlock=1*73
```
