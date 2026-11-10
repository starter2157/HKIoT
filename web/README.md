# Dashboard

Next.js, deployed on Vercel. Subscribes to NETPIE over MQTT (WebSocket transport)
and renders live readings, plus controls that publish commands back.

Every strong example report from past years had a real site rather than a stock
Freeboard panel — this is also where the UI/UX member's report section comes from.

## Shows

- Temperature, humidity, pitch, roll, vibration — live
- Alarm state, prominently
- Relay state **as reported by the device**, not as last requested
- Mode switch (auto / manual), setpoint, manual relay toggle
- "Last seen", from the `S` status frame — so a silent device is visible

## Getting started

```bash
npx create-next-app@15.0.3 .
npm install mqtt
```

Credentials go in `.env.local`, which is gitignored. Never put the NETPIE secret
in client-side code — use a read-only device key, or proxy through a route handler.

Payload shape: [../docs/PROTOCOL.md](../docs/PROTOCOL.md)
