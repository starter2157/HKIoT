'use client';

import ControlPanel from '@/components/ControlPanel';
import EventLog from '@/components/EventLog';
import Sparkline from '@/components/Sparkline';
import StatusBanner from '@/components/StatusBanner';
import TestPanel from '@/components/TestPanel';
import { useNetpie } from '@/lib/netpie';
import type { LockState } from '@/lib/types';

const one = (value: number) => value.toFixed(1);
const whole = (value: number) => value.toFixed(0);

/** Em dash rather than 0 — a missing reading is not a zero reading. */
function show(value: number | undefined, format: (n: number) => string) {
  return typeof value === 'number' ? format(value) : '—';
}

/** Distance is negative when the sensor heard no echo. */
function showDistance(value: number | undefined) {
  return typeof value === 'number' && value >= 0 ? value.toFixed(1) : '—';
}

const LOCK_WORDS: Record<LockState, string> = {
  LOCKED: 'Locked',
  UNLOCKED: 'Unlocked',
  OPEN: 'Door open',
  ALARM: 'Alarm',
  TEST: 'Test mode',
};

const clock = (at: number) =>
  new Date(at).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });

export default function Page() {
  const { connection, telemetry: t, history, events, lastSeen, stale, send } = useNetpie();

  const offline = connection !== 'online';
  const delivered = events.find((e) => e.ev === 'delivered');
  const empty = typeof t.empty === 'number' && t.empty >= 0 ? t.empty : undefined;

  return (
    <main className="shell">
      <header className="masthead">
        <h1>
          <span className="eyebrow">Smart parcel box</span>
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

      <StatusBanner telemetry={t} stale={stale} lastSeen={lastSeen} />

      {/* The one question an owner has. The distance trace beside it shows a
          parcel arriving as a step down. */}
      <section className="hero" aria-label="Parcel">
        <div>
          <p className="caption">Parcel</p>
          <p className="figure">
            {t.parcel === 1 ? 'Waiting' : t.parcel === 0 ? 'Empty' : '—'}
          </p>
          <p className="sub">
            {t.parcel === 1
              ? delivered ? `Delivered at ${clock(delivered.at)}` : 'Arrived before this page was opened'
              : 'The flag on the box rises when one arrives'}
            {' · '}
            {showDistance(t.dist)} cm to the floor
            {empty !== undefined ? `, empty is ${empty.toFixed(1)} cm` : ''}
          </p>
        </div>
        <Sparkline
          data={history.dist ?? []}
          color="var(--series-3)"
          label="Distance from the sensor to the floor"
          unit="cm"
          format={one}
        />
      </section>

      <section className="tiles" aria-label="Box state">
        <article className="tile">
          <p className="label">Lock</p>
          <p className="value">{t.st ? LOCK_WORDS[t.st] : '—'}</p>
          <p className="sub">
            {t.lock === 1 ? 'Latch engaged' : t.lock === 0 ? 'Latch released' : ''}
          </p>
        </article>

        <article className="tile">
          <p className="label">Door</p>
          <p className="value">
            {t.door === 1 ? 'Open' : t.door === 0 ? 'Closed' : '—'}
          </p>
          <p className="sub">
            Light {show(t.light, whole)}% · counts as open above {show(t.ldr_th, whole)}%
          </p>
          <Sparkline
            data={history.light ?? []}
            color="var(--series-2)"
            label="Light inside the box"
            unit="%"
            format={whole}
          />
        </article>

        <article className="tile">
          <p className="label">Inside the box</p>
          <p className="value">
            {show(t.t, one)}
            <span className="unit">°C</span>
          </p>
          <p className="sub">
            Humidity {show(t.h, whole)}%{t.hot === 1 ? ' · over 35 °C' : ''}
          </p>
          <Sparkline
            data={history.t ?? []}
            color="var(--series-1)"
            label="Temperature inside the box"
            unit="°C"
            format={one}
          />
        </article>
      </section>

      <div className="lower">
        <ControlPanel telemetry={t} disabled={offline} send={send} />
        <EventLog events={events} />
      </div>

      <TestPanel telemetry={t} disabled={offline} send={send} />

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
            <tr><th scope="row">State</th><td>{t.st ?? '—'}</td></tr>
            <tr><th scope="row">Parcel</th><td>{t.parcel === 1 ? 'Present' : 'None'}</td></tr>
            <tr><th scope="row">Distance</th><td>{showDistance(t.dist)} cm</td></tr>
            <tr><th scope="row">Empty-box distance</th><td>{empty !== undefined ? empty.toFixed(1) : '—'} cm</td></tr>
            <tr><th scope="row">Light</th><td>{show(t.light, whole)} %</td></tr>
            <tr><th scope="row">Door-open threshold</th><td>{show(t.ldr_th, whole)} %</td></tr>
            <tr><th scope="row">Door</th><td>{t.door === 1 ? 'Open' : 'Closed'}</td></tr>
            <tr><th scope="row">Latch</th><td>{t.lock === 1 ? 'Engaged' : 'Released'}</td></tr>
            <tr><th scope="row">Alarm</th><td>{t.alarm === 1 ? (t.mute === 1 ? 'Silenced' : 'Sounding') : 'Clear'}</td></tr>
            <tr><th scope="row">Temperature</th><td>{show(t.t, one)} °C</td></tr>
            <tr><th scope="row">Humidity</th><td>{show(t.h, whole)} %</td></tr>
            <tr><th scope="row">Firmware</th><td>{t.fw ?? '—'}</td></tr>
            <tr>
              <th scope="row">Device uptime</th>
              <td>{typeof t.up === 'number' ? `${t.up} s` : '—'}</td>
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
