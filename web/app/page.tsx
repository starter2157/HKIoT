'use client';

import ControlPanel from '@/components/ControlPanel';
import Sparkline from '@/components/Sparkline';
import StatusBanner from '@/components/StatusBanner';
import { useNetpie } from '@/lib/netpie';

const one = (value: number) => value.toFixed(1);
const whole = (value: number) => value.toFixed(0);
const two = (value: number) => value.toFixed(2);

/** Em dash rather than 0 — a missing reading is not a zero reading. */
function show(value: number | undefined, format: (n: number) => string) {
  return typeof value === 'number' ? format(value) : '—';
}

export default function Page() {
  const { connection, telemetry, history, lastSeen, stale, send } = useNetpie();

  const offline = connection !== 'online';
  const alarm = telemetry.alarm === 1;

  return (
    <main className="shell">
      <header className="masthead">
        <h1>
          <span className="eyebrow">Smart equipment monitor</span>
          HKT สาขา Native สาทร
        </h1>
        <p className="status" data-state={connection}>
          <span className="dot" aria-hidden="true" />
          {connection === 'online'
            ? 'Broker connected'
            : connection === 'connecting'
              ? 'Connecting…'
              : 'Broker unreachable'}
        </p>
      </header>

      <StatusBanner alarm={alarm} stale={stale} lastSeen={lastSeen} />

      {/* Exactly one hero figure on the page. */}
      <section className="hero" aria-label="Temperature">
        <div>
          <p className="caption">Temperature</p>
          <p className="figure">
            {show(telemetry.t, one)}
            <span className="unit">°C</span>
          </p>
        </div>
        <Sparkline
          data={history.t ?? []}
          color="var(--series-temp)"
          label="Temperature"
          unit="°C"
          format={one}
        />
      </section>

      <section className="tiles" aria-label="Other readings">
        <article className="tile">
          <p className="label">Humidity</p>
          <p className="value">
            {show(telemetry.h, whole)}
            <span className="unit">%RH</span>
          </p>
          <Sparkline
            data={history.h ?? []}
            color="var(--series-humid)"
            label="Humidity"
            unit="%RH"
            format={whole}
          />
        </article>

        <article className="tile">
          <p className="label">Vibration</p>
          <p className="value">
            {show(telemetry.vib, two)}
            <span className="unit">g</span>
          </p>
          <Sparkline
            data={history.vib ?? []}
            color="var(--series-vib)"
            label="Vibration"
            unit="g"
            format={two}
          />
        </article>

        <article className="tile">
          <p className="label">Tilt</p>
          <div className="pair">
            <div>
              <p className="value">{show(telemetry.pitch, one)}°</p>
              <p className="sub">Pitch</p>
            </div>
            <div>
              <p className="value">{show(telemetry.roll, one)}°</p>
              <p className="sub">Roll</p>
            </div>
          </div>
        </article>

        <article className="tile">
          <p className="label">Relay</p>
          <p className="value">
            {telemetry.relay === 1 ? 'On' : telemetry.relay === 0 ? 'Off' : '—'}
          </p>
          <p className="sub" style={{ fontSize: 'var(--text-micro)', color: 'var(--ink-muted)' }}>
            As reported by the device
          </p>
        </article>
      </section>

      <ControlPanel relay={telemetry.relay} disabled={offline} send={send} />

      {/* The table view: the relief channel for anyone the colours fail, and
          the quickest way to read exact values during a demo. */}
      <details className="readings">
        <summary>All readings as a table</summary>
        <table>
          <thead>
            <tr>
              <th scope="col">Measurement</th>
              <th scope="col">Value</th>
            </tr>
          </thead>
          <tbody>
            <tr><th scope="row">Temperature</th><td>{show(telemetry.t, one)} °C</td></tr>
            <tr><th scope="row">Humidity</th><td>{show(telemetry.h, whole)} %RH</td></tr>
            <tr><th scope="row">Pitch</th><td>{show(telemetry.pitch, one)}°</td></tr>
            <tr><th scope="row">Roll</th><td>{show(telemetry.roll, one)}°</td></tr>
            <tr><th scope="row">Vibration</th><td>{show(telemetry.vib, two)} g</td></tr>
            <tr><th scope="row">Alarm</th><td>{alarm ? 'Raised' : 'Clear'}</td></tr>
            <tr><th scope="row">Relay</th><td>{telemetry.relay === 1 ? 'On' : 'Off'}</td></tr>
            <tr><th scope="row">Firmware</th><td>{telemetry.fw ?? '—'}</td></tr>
            <tr>
              <th scope="row">Device uptime</th>
              <td>{typeof telemetry.up === 'number' ? `${telemetry.up} s` : '—'}</td>
            </tr>
          </tbody>
        </table>
      </details>

      <p className="footnote">
        2110366 Embedded System Laboratory · STM32F411RE + ESP32-S3 + NETPIE
      </p>
    </main>
  );
}
