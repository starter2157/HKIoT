# Weekly progress log

A short paragraph is submitted on MCV each week. Draft it here first so the report
can draw on it later, and so there is a record of who did what.

**Owner:** _name_ — one person is responsible for submitting this every week.

---

## Template

### Week of YYYY-MM-DD

**Done this week.** _What actually works now, not what was attempted._

**Blocked / at risk.** _Name the problem and who is on it._

**Next week.** _Concrete, assignable items._

---

## Week of 2026-11-10

**Done this week.** Repository created and scaffolded. Serial protocol between the
STM32 and the ESP32 specified (`docs/PROTOCOL.md` v1.0) so both halves can be built
in parallel. Pin assignments fixed, reusing the Lab 5 CubeMX configuration.

STM32 firmware written: MPU6050 and DHT11 drivers, the alarm and relay state
machine, frame encode/decode, and the FreeRTOS task wiring. The protocol and
control layers are free of HAL dependencies and covered by 58 host-side unit
tests, so the frame format and the alarm rules are verified without a board.

**Blocked / at risk.** None of the firmware has run on hardware yet — it
compiles and tests clean on the host, but the two drivers can only be proven on
the bench. DHT11 timing and the relay's active level are the open questions.

ESP32-S3 bridge written as well: WiFi, MQTT to NETPIE, and translation in both
directions between serial frames and JSON. The translation is generic rather
than field-by-field, so protocol changes do not require bridge changes.

Both implementations of the protocol are now cross-tested against each other —
110 host checks in total. Writing the same specification twice in two languages
is where silent disagreements hide, and the cross-test caught one real bug
before any hardware existed.

**Blocked / at risk.** Still nothing has run on hardware. Open questions remain
the DHT11 timing, the relay's active level, and the NETPIE shadow payload shape.

Dashboard built: Next.js, live MQTT subscription to the device shadow, command
publishing, and a demo mode that runs the whole interface on synthetic data —
useful for building without hardware and as insurance if the venue WiFi fails
during the presentation. Colours were validated for contrast and colour-vision
deficiency against both themes rather than picked by eye.

**Blocked / at risk.** Still nothing has run on hardware. Open questions remain
the DHT11 timing, the relay's active level, and the NETPIE shadow payload shape.

The STM32 half was then deliberately cleared: we are building that side
ourselves rather than inheriting it, so `docs/CUBEMX.md` is the
walkthrough for creating the project from scratch. The host tests under
`tests/` stay as an executable specification — write `proto.c` and `control.c`
until they pass.

**Next week.** Create the CubeMX project per `docs/CUBEMX.md` and bring up each
peripheral alone: relay clicking, MPU6050 `WHO_AM_I` = 0x68, a plausible DHT11
reading. Flash the ESP32 and confirm it reaches NETPIE, which also settles the
shadow payload shape the dashboard assumes.

## Week of 2026-11-10 (later)

**Done this week.** The cloud half works end to end. The ESP32-S3 is flashed,
joins WiFi and connects to NETPIE; the dashboard connects too, and a command
clicked in the browser reaches the ESP32 as the exact protocol frame the spec
predicts (`#C,relay=1*00`, checksum included). Telemetry runs on a Message API
topic rather than the device shadow, because the free tier allows 500,000
shadow writes a month and 1 Hz would spend that in under six days.

Three problems found and fixed on the way: the ESP32 restarted its WiFi
association on every loop pass and never connected; the two NETPIE devices had
to share a Group, not merely a project, before `@msg` traffic flowed; and the
project had to move out of iCloud-synced `~/Documents`, where offloaded files
were hanging every build.

**Blocked / at risk.** The STM32 has still never run on hardware, and none of
the three sensors has been powered.

**Next week.** Flash the STM32, bring up MPU6050 then DHT11 on the console,
wire STM32 ↔ ESP32 for live readings on the dashboard, then the relay.

## Week of 2026-11-30

**Done this week.** The project changed direction and now works end to end on
real hardware. The MPU6050 never answered on the bench, so the equipment
monitor became a **Smart Parcel Box** built from parts we already had:
HY-SRF05 (parcel present), LDR (door opened), DHT11 (temperature inside), two
servos (latch and "parcel waiting" flag), buzzer, status LED and a KY-019 relay
switching a USB lamp as the alarm beacon. The serial protocol (now v2.0), the
ESP32 bridge and the NETPIE setup carried over; the dashboard was rebuilt
around the parcel, lock and event log.

We created the STM32CubeIDE project ourselves from the walkthrough in
`docs/SETUP.md` § 1 (TIM3 servo PWM, TIM4 PWM-input for the echo, ADC1 for the
LDR, I2C1 removed). All parcel and lock decisions live in `parcel.c`, which has
no HAL dependency and is covered by host tests — 184 checks across
`test_proto`, `test_parcel` and `test_interop`.

On the bench every function in the test plan (`docs/SETUP.md` § 4.5) passed:
delivery, pickup, auto-relock, the 30-second unlock window, tamper alarm with
buzzer and beacon, silencing from the dashboard and from the USER button,
recalibration, the light threshold, and live temperature and humidity.

Found and fixed during bring-up:
- **Commands stopped reaching the STM32.** A single receive error on USART1
  made the HAL abort the DMA reception, and nothing restarted it. Firmware
  0.2.1 re-arms reception after any error and pulls PA10 up so the line does
  not float while the ESP32 resets.
- **A silent bridge was ambiguous.** The ESP32 printed nothing when frames
  arrived, which looked the same as nothing arriving. It now reports
  `link: N bytes, N published …` every 10 seconds.
- **Dashboard flickering between connected and unreachable** was two pages
  sharing one NETPIE Client ID; only one viewer can be open at a time.
- The HY-SRF05 echo can go straight to D10: PB6 is 5 V tolerant (FT) on the
  F411, so the voltage divider is optional.

**Blocked / at risk.** Nothing blocking. The TA still needs to be told about
the sensor change from the original proposal.

**Next week.** Mount everything in the box, set the servo angles and the light
threshold in the demo room, set `DEBUG_ECHO` to 0, write the report (each
member's section), rehearse the 4-minute demo and record a backup video.
