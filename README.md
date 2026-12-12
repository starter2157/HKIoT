# Smart Parcel Box

Final project — **2110366 Embedded System Laboratory**, Chulalongkorn University, 2026/1
Group: **HKT สาขา Native สาทร**

A parcel box that knows when a delivery arrives, locks itself, sounds an alarm if
it is forced open, and unlocks from a phone — and keeps raising the alarm even
with the internet down, because every decision is made on the STM32.

> The project began as an equipment monitor built around an MPU6050. That sensor
> did not work on the bench, so the design moved to the parcel box; the protocol,
> ESP32 bridge, NETPIE setup and dashboard plumbing carried over unchanged.

**Setup, wiring, dashboard and box assembly (Thai): [docs/SETUP.md](docs/SETUP.md)**

## Architecture

```
  HY-SRF05 ──TIM4──┐                       ┌──► Servo ×2 (latch, flag)  TIM3
  LDR ───────ADC1──┤   STM32F411RE         ├──► Buzzer, status LED      GPIO
  DHT11 ─────TIM1──┘   sense + decide ─────┴──► Relay → USB light       GPIO
                            │ USART1
                            ▼
                        ESP32-S3 ──WiFi──► NETPIE ──MQTT──► web dashboard
```

The STM32 owns all real-time work: sampling, the parcel and lock state machine,
and every actuator. The ESP32 is **only** transport — it parses a line, publishes JSON,
subscribes to commands and forwards them. Keeping that boundary sharp is what makes
each half testable on its own.

## Hardware

| Part | Role | Interface |
|---|---|---|
| STM32 NUCLEO-F411RE | decisions, sensing, actuation | — |
| ESP32-S3 | WiFi bridge to NETPIE | USART1 |
| HY-SRF05 ultrasonic | parcel present / absent | TIM4 PWM input |
| LDR | door opened (light inside the box) | ADC1 |
| KY-015 DHT11 | temperature and humidity inside the box | TIM1 input capture |
| Micro servo ×2 | door latch, "parcel waiting" flag | TIM3 PWM |
| Buzzer | delivery chirp, tamper alarm | GPIO |
| Status LED | locked / unlocked | GPIO |
| KY-019 relay + USB light | lit while the door is open, flashes on alarm | GPIO |

Wiring and pin assignments: [docs/SETUP.md § 2](docs/SETUP.md#2-การต่อวงจร-wiring)

## Repository layout

```
EquipmentMonitor/   STM32CubeIDE project
esp32/     ESP32-S3 firmware — UART bridge, WiFi, MQTT to NETPIE
web/       dashboard (Next.js, deployed on Vercel)
docs/      setup guide, protocol spec, report, weekly progress log
tests/     host-side unit tests for the hardware-independent firmware
```

Run the firmware tests with `make -C tests` — no board required.

## Documents

| | |
|---|---|
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | STM32 ↔ ESP32 serial protocol — **read before writing either side** |
| [docs/SETUP.md](docs/SETUP.md) | STM32 setup, wiring, dashboard setup, box assembly (Thai) |
| [docs/REPORT.md](docs/REPORT.md) | final report, written as we go |
| [docs/PROGRESS.md](docs/PROGRESS.md) | weekly progress log (submitted on MCV) |

## Getting started

Each sub-project has its own README:

- [docs/SETUP.md](docs/SETUP.md) — start here
- [esp32/README.md](esp32/README.md)
- [web/README.md](web/README.md)

Credentials are never committed. Copy `esp32/config.h.example` to `esp32/config.h`
and fill in your own WiFi and NETPIE keys — `config.h` is gitignored.

## Team

| Member | Student ID | Role |
|---|---|---|
| _TBD_ | | System architecture + integration |
| _TBD_ | | STM32 firmware |
| _TBD_ | | ESP32 + cloud |
| _TBD_ | | UI/UX + documentation |

## Status

- [x] Peripherals brought up individually
- [x] Protocol implemented on both ends
- [x] End-to-end reading visible on dashboard
- [x] Downlink control (dashboard → box: unlock, lock, silence, calibration)
- [x] Parcel, lock and tamper logic tested on the bench ([test plan](docs/SETUP.md#45-ทดสอบทีละฟังก์ชัน))
- [ ] Assemble into the box and calibrate in the demo room
- [ ] Set `DEBUG_ECHO` to 0, report, demo rehearsal, backup video
