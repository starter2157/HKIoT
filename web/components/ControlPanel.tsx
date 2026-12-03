'use client';

import { useState } from 'react';

import type { Command, Telemetry } from '@/lib/types';

interface Props {
  telemetry: Telemetry;
  disabled: boolean;
  send: (command: Command) => void;
}

/**
 * Commands are fire-and-forget. The box reports its state back every second,
 * so each button is enabled by what the box *says* it is doing, not by what
 * was last clicked: a lost command just leaves the button available to press
 * again, and the page never claims a lock that did not happen.
 */
export default function ControlPanel({ telemetry: t, disabled, send }: Props) {
  const [threshold, setThreshold] = useState('');

  const canUnlock = t.st === 'LOCKED' || t.st === 'ALARM';
  const canLock = t.st === 'UNLOCKED';
  const canSilence = t.st === 'ALARM' && t.mute !== 1;

  const applyThreshold = () => {
    const value = Number.parseInt(threshold, 10);
    if (Number.isInteger(value) && value >= 0 && value <= 100) {
      send({ ldr_th: value });
      setThreshold('');
    }
  };

  return (
    <section className="controls" aria-labelledby="controls-heading">
      <h2 id="controls-heading">Control</h2>

      <div className="actions">
        <button type="button" className="action primary"
                disabled={disabled || !canUnlock} onClick={() => send({ unlock: 1 })}>
          Unlock
        </button>
        <button type="button" className="action"
                disabled={disabled || !canLock} onClick={() => send({ lock: 1 })}>
          Lock now
        </button>
        <button type="button" className="action danger"
                disabled={disabled || !canSilence} onClick={() => send({ silence: 1 })}>
          Silence alarm
        </button>
      </div>

      <h2>Calibration</h2>

      <div className="control-row">
        <label className="legend" htmlFor="threshold">Door-open light</label>
        <span className="setpoint">
          <input
            id="threshold"
            type="number"
            inputMode="numeric"
            min="0"
            max="100"
            step="1"
            placeholder={t.ldr_th !== undefined ? String(t.ldr_th) : '50'}
            value={threshold}
            disabled={disabled}
            onChange={(event) => setThreshold(event.target.value)}
            onKeyDown={(event) => { if (event.key === 'Enter') applyThreshold(); }}
          />
          <span aria-hidden="true">%</span>
        </span>
        <button type="button" className="action"
                disabled={disabled || threshold === ''} onClick={applyThreshold}>
          Apply
        </button>
        <span className="legend">
          Now {t.ldr_th ?? '—'}%. Set it between the light reading with the door shut and open.
        </span>
      </div>

      <div className="control-row">
        <span className="legend">Empty box</span>
        <button type="button" className="action"
                disabled={disabled || t.parcel === 1 || t.door === 1}
                onClick={() => send({ cal: 1 })}>
          Recalibrate
        </button>
        <span className="legend">
          Now {typeof t.empty === 'number' && t.empty >= 0 ? `${t.empty.toFixed(1)} cm` : 'not measured'}.
          Only with the box empty and the door shut.
        </span>
      </div>
    </section>
  );
}
