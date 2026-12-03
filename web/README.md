# Dashboard

Next.js on Vercel. Subscribes to the device's NETPIE shadow over MQTT-in-the-
browser, renders live readings, and publishes commands back.

## Running it

```bash
npm install
cp .env.local.example .env.local   # fill in, or just set NEXT_PUBLIC_DEMO=1
npm run dev
```

**Demo mode.** `NEXT_PUBLIC_DEMO=1` feeds the page synthetic telemetry at 1 Hz
and knocks the device about every 40 seconds so the alarm path is visible. Two
uses: building the interface before the hardware exists, and having something to
present if the venue's WiFi dies mid-demo. Worth keeping.

## Credentials — read this before deploying

The `NEXT_PUBLIC_` prefix means these values **reach the browser**. Anyone with
the page can read them.

Create a **second client** in the same NETPIE device group for the dashboard.
Two reasons: NETPIE will not let two connections share one Client ID, so sharing
the device's would knock the ESP32 offline; and a browser-visible key should be
one you can revoke without touching the device.

The proper fix is to proxy MQTT through a server route so no key reaches the
browser at all. That is more than this project needs, but say so in the report if
asked about it — knowing the limitation is worth more than pretending there
isn't one.

## Open it in one place only

Every open copy of the page connects to NETPIE with the **same Client ID** —
NETPIE requires the ID of a registered device, so it cannot be randomised per
viewer. When a second copy connects, NETPIE drops the first; both auto-reconnect
every 2 seconds, and they knock each other off forever. The header flickers
between "Broker connected" and "Broker unreachable", and commands sent in the
disconnected half of each cycle are lost.

So during the demo, keep the dashboard open on **one** screen. If you need it on
two (laptop and phone), register a second dashboard device in the same NETPIE
Group and give each viewer its own keys.

## Topics

| | |
|---|---|
| subscribe | `@msg/data` — live telemetry from the ESP32 |
| publish | `@msg/cmd` — `{"unlock":1}`, `{"lock":1}`, `{"silence":1}`, `{"ldr_th":45}`, `{"cal":1}` |

Both devices must be in the **same NETPIE Group** — being in the same project
is not enough. In the portal: **Group → Create**, open the group, **Manage
Device**, move both devices across, **SAVE**, then reconnect both. Without
this, each side connects happily and `@msg` traffic silently goes nowhere.

Telemetry uses a Message API topic rather than the device shadow, to stay inside
the free tier's quota — `esp32/README.md` explains the arithmetic. The parser
accepts both the flat payload and a shadow-style `{"data":{...}}` wrapper, so
switching back costs one topic string on each side.

## Design notes

Worth being able to defend these in the demo:

- **The colours are validated, not chosen by eye.** Series hues and the status
  palette were run through a contrast and colour-vision-deficiency check against
  both the light and the dark surface. Dark mode is a selected set of steps for
  the dark background, not an inverted light mode.
- **Status never rides on colour alone.** Every state carries an icon and a
  worded headline, so it survives colourblindness, greyscale print and
  forced-colours mode.
- **One hero.** "Is there a parcel?" leads; everything else is secondary. A page
  where five things are all the biggest thing has no hierarchy at all. The trace
  beside it is the distance reading, so a delivery shows as a step down.
- **Buttons follow what the box reports, not what was last clicked.** Unlock is
  only live while the box says it is locked, Silence only while it is sounding.
  If a command is lost the display corrects itself within a second, so a button
  never lies about the state of the hardware.
- **Events are a log, not a reading.** `E` frames go into the list with the time
  they arrived — the STM32 has no clock — and never overwrite the box's state.
- **A table view** sits behind a disclosure at the bottom — the accessibility
  relief channel, and the fastest way to read exact values during a demo.
- Sparklines are single-series, so they carry no legend: the tile label names
  the series and the current value is printed beside it.

## Deploying

Push to GitHub, import the repo on Vercel, set the root directory to `web/`, and
add the `NEXT_PUBLIC_*` variables in the project settings. Vercel builds on every
push to `main`.
