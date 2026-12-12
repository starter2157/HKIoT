'use client';

import type { Command, Telemetry, TestOutput } from '@/lib/types';

interface Props {
  telemetry: Telemetry;
  disabled: boolean;
  send: (command: Command) => void;
}

interface Part {
  key: TestOutput;
  name: string;
  where: string;
  off: string;
  on: string;
}

/** Every output the STM32 drives, in the order they are wired in SETUP.md. */
const PARTS: Part[] = [
  { key: 'latch', name: 'Latch servo', where: 'D12 · TIM3 CH1', off: 'Open', on: 'Locked' },
  { key: 'flag',  name: 'Flag servo',  where: 'D11 · TIM3 CH2', off: 'Down', on: 'Up' },
  { key: 'buzz',  name: 'Buzzer',      where: 'D4 · GPIO',      off: 'Off',  on: 'On' },
  { key: 'led',   name: 'Status LED',  where: 'D5 · GPIO',      off: 'Off',  on: 'On' },
  { key: 'lamp',  name: 'Relay lamp',  where: 'A5 · relay',     off: 'Off',  on: 'On' },
];

const one = (value: number | undefined) =>
  typeof value === 'number' ? value.toFixed(1) : '—';

/**
 * Drive each part by hand — for bring-up and for showing each one on cue in
 * the demo.
 *
 * Like the rest of the page, a switch shows what the box *reports*, not what
 * was clicked: the box answers every test command with a status frame, so a
 * lost command leaves the switch where it was rather than lying about a servo.
 */
export default function TestPanel({ telemetry: t, disabled, send }: Props) {
  const testing = t.st === 'TEST';
  const echo = typeof t.dist === 'number' && t.dist >= 0 ? `${t.dist.toFixed(1)} cm` : 'no echo';

  return (
    <section className="controls test-panel" aria-labelledby="test-heading">
      <div className="test-head">
        <h2 id="test-heading">Test each part</h2>
        <button
          type="button"
          className={testing ? 'action' : 'action primary'}
          disabled={disabled || t.st === undefined}
          onClick={() => send({ test: testing ? 0 : 1 })}
        >
          {testing ? 'End test mode' : 'Start test mode'}
        </button>
      </div>

      <p className="test-note">
        {testing
          ? 'Automatic control is paused. Opening the lid will not raise the alarm. '
            + 'Ending test mode re-arms the box once the door has been shut for 3 seconds.'
          : 'Pauses the automatic logic so each output follows a switch below. '
            + 'Entering test mode never moves the latch by itself.'}
      </p>

      <div className="test-grid" role="group" aria-label="Outputs" aria-disabled={!testing}>
        {PARTS.map((part) => {
          const value = t[part.key];
          return (
            <div className="test-row" key={part.key}>
              <span className="legend">
                {part.name}
                <span className="where">{part.where}</span>
              </span>
              <span className="segmented">
                <button
                  type="button"
                  aria-pressed={testing && value === 0}
                  disabled={disabled || !testing}
                  onClick={() => send({ [part.key]: 0 })}
                >
                  {part.off}
                </button>
                <button
                  type="button"
                  aria-pressed={testing && value === 1}
                  disabled={disabled || !testing}
                  onClick={() => send({ [part.key]: 1 })}
                >
                  {part.on}
                </button>
              </span>
            </div>
          );
        })}
      </div>

      <dl className="test-sensors">
        <div><dt>Ultrasonic</dt><dd>{echo}</dd></div>
        <div>
          <dt>LDR</dt>
          <dd>{typeof t.light === 'number' ? `${t.light}%` : '—'}{t.door === 1 ? ' · reads as open' : ''}</dd>
        </div>
        <div>
          <dt>DHT11</dt>
          <dd>{one(t.t)} °C · {typeof t.h === 'number' ? `${t.h}%` : '—'}</dd>
        </div>
      </dl>
    </section>
  );
}
