# ESP32-S3 bridge

Transport only. It parses a line from the STM32, publishes JSON to NETPIE, and
turns incoming MQTT commands back into serial frames. It holds no application
state and makes no decisions — all of that lives on the STM32.

## Setup

1. Copy the credentials template and fill it in:

   ```bash
   cp config.h.example config.h
   ```

   `config.h` is gitignored. Never commit real keys.

2. Create a device on [netpie.io](https://netpie.io) and copy its Client ID,
   Token and Secret into `config.h`.

## Wiring

| ESP32-S3 | STM32 |
|---|---|
| RX | PA9 (USART1 TX) |
| TX | PA10 (USART1 RX) |
| GND | GND |

Both are 3.3 V logic, so no level shifter. The ground connection is not optional.

## Behaviour

- Read a line, verify its checksum, drop it silently if it fails.
- A `D` frame becomes JSON published to `@shadow/data/update`.
- A message on `@msg/cmd` becomes a `C` frame written to the UART.
- Reconnect to WiFi and to the broker on loss, with backoff. Do not block the
  serial read while reconnecting — the STM32 keeps sending regardless.

Protocol: [../docs/PROTOCOL.md](../docs/PROTOCOL.md)
