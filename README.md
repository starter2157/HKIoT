# Smart Equipment Monitor

Final project — **2110366 Embedded System Laboratory**, Chulalongkorn University, 2026/1
Group: **HKT สาขา Native สาทร**

> Working title. Rename here and in `docs/REPORT.md` once the team agrees.

An IoT node that logs temperature, humidity and motion to the cloud, raises an alarm
on abnormal vibration or tilt, and switches a load through a relay — either
automatically from a threshold or remotely from the dashboard.

## Architecture

```
  MPU6050 ──I²C1──┐
  DHT11   ──1-wire┤   STM32F411RE  ──USART1──  ESP32-S3  ──WiFi──  NETPIE  ──MQTT──  web
  Relay   ──GPIO──┘   sense+process              bridge             broker          dashboard
                            │
                         USART2 ──► ST-LINK VCP (debug console)
```

The STM32 owns all real-time work: sampling, filtering, the alarm state machine and
relay actuation. The ESP32 is **only** transport — it parses a line, publishes JSON,
subscribes to commands and forwards them. Keeping that boundary sharp is what makes
each half testable on its own.

## Hardware

| Part | MCV list no. | Interface |
|---|---|---|
| STM32 NUCLEO-F411RE | — | — |
| ESP32-S3 NodeMCU | — | — |
| MPU6050 gyro/accelerometer (GY-521) | 42 | I²C |
| KY-015 temperature + humidity (DHT11) | 13 | single-wire |
| KY-019 5 V relay | 17 | GPIO |

Wiring and pin assignments: [docs/HARDWARE.md](docs/HARDWARE.md)

## Repository layout

```
EquipmentMonitor/   STM32CubeIDE project — peripherals configured, firmware to write
esp32/     ESP32-S3 firmware — UART bridge, WiFi, MQTT to NETPIE
web/       dashboard (Next.js, deployed on Vercel)
docs/      protocol spec, hardware notes, report, weekly progress log
tests/     host-side unit tests for the hardware-independent firmware
```

Run the firmware tests with `make -C tests` — no board required.

## Documents

| | |
|---|---|
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | STM32 ↔ ESP32 serial protocol — **read before writing either side** |
| [docs/CUBEMX.md](docs/CUBEMX.md) | creating the STM32 project, click by click |
| [docs/HARDWARE.md](docs/HARDWARE.md) | pin map, wiring, power and safety notes |
| [docs/REPORT.md](docs/REPORT.md) | final report, written as we go |
| [docs/PROGRESS.md](docs/PROGRESS.md) | weekly progress log (submitted on MCV) |

## Getting started

Each sub-project has its own README:

- [docs/CUBEMX.md](docs/CUBEMX.md) — the STM32 project does not exist yet; this builds it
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

- [ ] Peripherals brought up individually
- [ ] Protocol implemented on both ends
- [ ] End-to-end reading visible on dashboard
- [ ] Downlink control (dashboard → relay)
- [ ] Alarm logic + hardening
- [ ] Report, demo rehearsal, backup video
