# STM32 ↔ ESP32 serial protocol

**Version 2.1 — parcel box.** Agree on this before writing either side. Both halves
can then be built in parallel and tested alone against a serial terminal.

> v1.0 carried the equipment monitor's tilt and vibration fields. v2.0 replaces
> the message contents; the framing, checksum and MQTT topics are unchanged, and
> the ESP32 bridge needed no change because it translates fields generically.
>
> v2.1 adds **test mode** (`st=TEST`, the `test`/`latch`/`flag`/`buzz`/`led`/`lamp`
> commands, their echo in `S`, and the `test_start`/`test_end` events). It is
> purely additive: a v2.0 STM32 ignores the new command keys, and the bridge
> again needed no change.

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
| `st` | — | lock state: `LOCKED`, `UNLOCKED`, `OPEN`, `ALARM`, or `TEST` while test mode is on |
| `parcel` | 0/1 | a parcel is in the box |
| `dist` | cm | ultrasonic distance to the floor, 1 decimal; `-1.0` = no echo |
| `light` | % | light inside the box, 0-100 |
| `door` | 0/1 | door open (light held above the threshold for 1.5 s) |
| `lock` | 0/1 | latch engaged |
| `alarm` | 0/1 | tamper alarm raised |
| `mute` | 0/1 | alarm raised but silenced |
| `hot` | 0/1 | inside temperature over 35 °C |
| `t` | °C | temperature inside the box, 1 decimal |
| `h` | %RH | relative humidity, integer |

```
#D,st=LOCKED,parcel=1,dist=15.2,light=8,door=0,lock=1,alarm=0,mute=0,hot=0,t=31.0,h=55*11
#D,st=ALARM,parcel=0,dist=-1.0,light=92,door=1,lock=1,alarm=1,mute=0,hot=0,t=-0.5,h=40*7E
```

Everything is reported as the box *is*, not as it was asked to be, so the
dashboard self-corrects within a second if a command is lost.

### `E` — event, STM32 → ESP32, the moment it happens

| `ev` | When |
|---|---|
| `delivered` | a parcel appeared in a shut box |
| `picked_up` | the parcel is gone, judged once the door is shut again |
| `tamper` | the door opened while locked |
| `silenced` | the alarm was silenced, from the dashboard or the USER button |
| `unlocked` | the owner released the latch |
| `opened` | the door opened while unlocked |
| `locked` | the box locked itself or was locked |
| `hot` | the inside crossed 35 °C |
| `calibrated` | the empty-box distance was (re)measured |
| `test_start` | test mode began; the automatic logic is paused |
| `test_end` | test mode ended, by command or after 120 s without a test command |

```
#E,ev=delivered*23
```

Names are `[a-z_]`, at most 24 characters; the encoder refuses anything else, so
an event name can never smuggle a `,` or `*` into a frame. The STM32 has no clock,
so the receiver stamps the time of arrival.

### `C` — command, ESP32 → STM32, on demand

| Key | Meaning |
|---|---|
| `unlock` | `1` — release the latch (from `LOCKED`, or stand down an `ALARM`) |
| `lock` | `1` — engage the latch (only from `UNLOCKED`; an open door relocks by itself) |
| `silence` | `1` — stop the alarm sounding |
| `ldr_th` | `0`-`100` — light % above which the door counts as open |
| `cal` | `1` — re-measure the empty-box distance (box empty, door shut) |
| `test` | `1` — enter test mode, `0` — leave it (back to `OPEN`, re-arms once the door is shut 3 s) |
| `latch` | test mode only: `1` latch servo to the locked angle, `0` to the open angle |
| `flag` | test mode only: `1` flag servo up, `0` down |
| `buzz` | test mode only: `1` buzzer on, `0` off |
| `led` | test mode only: `1` status LED on, `0` off |
| `lamp` | test mode only: `1` relay (USB lamp) on, `0` off |

Keys are optional; send only what you want done. A flag key is honoured only as
exactly `1`, a test-mode key only as exactly `0` or `1`, and an out-of-range
`ldr_th` is dropped. While test mode is on, `unlock`, `lock` and `silence` are
ignored; the output keys are ignored whenever it is off.

```
#C,unlock=1*73
#C,silence=1*18
#C,ldr_th=45*6A
#C,cal=1*0D
#C,test=1*75
#C,latch=0*10
#C,lamp=1*73
#C,test=0*74
```

### `S` — status, STM32 → ESP32, at boot, every 60 s, and after a settings change

| Key | Meaning |
|---|---|
| `fw` | firmware version |
| `up` | uptime in seconds |
| `ldr_th` | current door-open threshold, % |
| `empty` | calibrated empty-box distance, cm; `-1.0` until measured |
| `test`, `latch`, `flag`, `buzz`, `led`, `lamp` | **only while test mode is on**: `test=1` and each output's current state, 0/1. Sent again after every test command, so the dashboard shows what the box actually did |

```
#S,fw=0.2.0,up=1423,ldr_th=50,empty=25.0*21
#S,fw=0.3.0,up=75,ldr_th=50,empty=25.0,test=1,latch=0,flag=1,buzz=0,led=0,lamp=1*25
```

Lets the dashboard show the calibration and detect a silent STM32.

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

The ESP32 converts every verified frame to flat JSON, tagged with its type, and
publishes it:

```json
{ "type": "D", "st": "LOCKED", "parcel": 1, "dist": 15.2, "light": 8, "door": 0,
  "lock": 1, "alarm": 0, "mute": 0, "hot": 0, "t": 31.0, "h": 55 }
{ "type": "E", "ev": "delivered" }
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
