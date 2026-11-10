# STM32 ↔ ESP32 serial protocol

**Version 1.0.** Agree on this before writing either side. Both halves can then be
built in parallel and tested alone against a serial terminal.

## Link

| | |
|---|---|
| STM32 | `USART1`, PA9 TX → ESP32 RX, PA10 RX ← ESP32 TX |
| Baud | 115200, 8N1, no flow control |
| Encoding | printable ASCII, `\n`-terminated lines |

Both boards are 3.3 V logic, so the lines connect directly. Grounds must be tied.

## Frame

```
#<type>,<key>=<value>,<key>=<value>*<checksum>\n
```

- `#` starts the frame. Anything before it on a line is discarded.
- `<type>` is a single uppercase letter.
- Fields are `key=value`, comma-separated, no spaces.
- `*` ends the payload; the two characters after it are the checksum.
- The checksum is the **XOR of every character between `#` and `*`, exclusive**,
  printed as two uppercase hex digits. This is the NMEA 0183 scheme.
- A receiver silently drops any frame whose checksum fails. It does not retry —
  the next one is a second away.

Lines are at most 120 characters.

## Message types

### `D` — data, STM32 → ESP32, 1 Hz

| Key | Unit | Meaning |
|---|---|---|
| `t` | °C | temperature, 1 decimal |
| `h` | %RH | relative humidity, integer |
| `pitch` | degrees | from accelerometer |
| `roll` | degrees | from accelerometer |
| `vib` | g | vibration magnitude, `abs(‖a‖ − 1 g)`, filtered |
| `alarm` | 0/1 | alarm state machine output |
| `relay` | 0/1 | relay state as actually driven |

```
#D,t=24.5,h=61,pitch=1.2,roll=-0.6,vib=0.03,alarm=0,relay=1*71
```

`relay` is reported back so the dashboard shows the **actual** state rather than
the last state it asked for. If a command is lost, the UI self-corrects within a second.

### `C` — command, ESP32 → STM32, on demand

| Key | Meaning |
|---|---|
| `relay` | `0`/`1` — force the relay. Only honoured in manual mode. |
| `mode` | `auto` (threshold-driven) or `manual` (dashboard-driven) |
| `sp` | setpoint in °C for auto mode |

Keys are optional; send only what changes.

```
#C,relay=1,mode=manual*08
#C,mode=auto,sp=28.0*58
```

### `S` — status, STM32 → ESP32, on boot and every 60 s

| Key | Meaning |
|---|---|
| `fw` | firmware version |
| `up` | uptime in seconds |

```
#S,fw=0.1.0,up=1423*72
```

Lets the dashboard show "device last seen" and detect a silent STM32.

## Checksum reference

```c
/* XOR of the payload between '#' and '*', exclusive. */
static uint8_t frame_checksum(const char *payload, size_t len)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum ^= (uint8_t)payload[i];
    }
    return sum;
}
```

```js
// ESP32 / JavaScript equivalent
const checksum = (payload) =>
  [...payload]
    .reduce((sum, c) => sum ^ c.charCodeAt(0), 0)
    .toString(16)
    .toUpperCase()
    .padStart(2, '0');
```

## Receiving

Parse with a small state machine, not `scanf` on a whole buffer:

1. Discard bytes until `#`.
2. Accumulate into a line buffer until `\n`, or until 120 characters — then drop
   the frame and resynchronise.
3. Split at `*`, verify the checksum, reject on mismatch.
4. Split the payload on `,`, then each field on `=`.

On the STM32 use UART idle-line detection with DMA (Lab 7) so receiving costs no
CPU time. On the ESP32 a simple `readStringUntil('\n')` is adequate.

**Unknown keys must be ignored, not treated as errors.** That lets one side add a
field without breaking the other, which matters when two people are working in parallel.

## Testing without a partner board

Every frame is typeable. Open a serial terminal at 115200 on a USB-serial adapter
and send a `C` frame by hand to test the STM32; watch `D` frames scroll to test
the uplink. Neither half needs the other to make progress.

## MQTT mapping (ESP32 → NETPIE)

The ESP32 converts a verified `D` frame to JSON and publishes it:

```json
{ "t": 24.5, "h": 61, "pitch": 1.2, "roll": -0.6,
  "vib": 0.03, "alarm": 0, "relay": 1 }
```

| Direction | Topic |
|---|---|
| publish | `@msg/data` |
| subscribe | `@msg/cmd` |

A message arriving on `@msg/cmd` is translated into a `C` frame and written to the
UART. The ESP32 holds no state of its own.

Telemetry uses a Message API topic rather than the device shadow: the free tier
allows 500,000 shadow writes a month against 9,000,000 real-time messages, and
at 1 Hz only the second figure is survivable.
