'use client';

import { useEffect, useState } from 'react';

import type { Command } from '@/lib/types';

interface Props {
  relay: number | undefined;
  disabled: boolean;
  send: (command: Command) => void;
}

/**
 * Commands are fire-and-forget: the device reports its own relay state back in
 * every frame, so the UI follows what the hardware actually did rather than
 * what it was asked to do. A lost command corrects itself within a second and
 * the operator never sees a button that lies.
 */
export default function ControlPanel({ relay, disabled, send }: Props) {
  const [mode, setMode] = useState<'auto' | 'manual'>('auto');
  const [setpoint, setSetpoint] = useState('28.0');

  // The device, not this component, is the source of truth for mode. Until it
  // reports mode back (a future protocol field) this mirrors local intent only.
  useEffect(() => {
    if (disabled) setMode('auto');
  }, [disabled]);

  const commit = (next: Command) => {
    send(next);
  };

  return (
    <section className="controls" aria-labelledby="controls-heading">
      <h2 id="controls-heading">Control</h2>

      <div className="control-row">
        <span className="legend" id="mode-legend">Mode</span>
        <div className="segmented" role="group" aria-labelledby="mode-legend">
          {(['auto', 'manual'] as const).map((option) => (
            <button
              key={option}
              type="button"
              aria-pressed={mode === option}
              disabled={disabled}
              onClick={() => {
                setMode(option);
                commit({ mode: option });
              }}
            >
              {option === 'auto' ? 'Automatic' : 'Manual'}
            </button>
          ))}
        </div>
      </div>

      <div className="control-row">
        <span className="legend" id="relay-legend">Relay</span>
        <div className="segmented" role="group" aria-labelledby="relay-legend">
          {([1, 0] as const).map((value) => (
            <button
              key={value}
              type="button"
              aria-pressed={relay === value}
              disabled={disabled || mode !== 'manual'}
              onClick={() => commit({ relay: value })}
            >
              {value === 1 ? 'On' : 'Off'}
            </button>
          ))}
        </div>
        {mode !== 'manual' && (
          <span className="legend">Switch to manual to drive the relay directly.</span>
        )}
      </div>

      <div className="control-row">
        <label className="legend" htmlFor="setpoint">Setpoint</label>
        <span className="setpoint">
          <input
            id="setpoint"
            type="number"
            inputMode="decimal"
            step="0.5"
            min="-10"
            max="60"
            value={setpoint}
            disabled={disabled || mode !== 'auto'}
            onChange={(event) => setSetpoint(event.target.value)}
            onBlur={() => {
              const value = Number.parseFloat(setpoint);
              if (Number.isFinite(value)) commit({ sp: value });
            }}
          />
          <span aria-hidden="true">°C</span>
        </span>
      </div>
    </section>
  );
}
