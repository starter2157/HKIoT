'use client';

import mqtt, { MqttClient } from 'mqtt';
import { useCallback, useEffect, useRef, useState } from 'react';

import type { Command, ConnectionState, Telemetry } from './types';

/** Samples kept per metric. At 1 Hz this is the last minute. */
const HISTORY_LENGTH = 60;

/** The device is considered stale if nothing arrives for this long. */
const STALE_AFTER_MS = 10_000;

/**
 * Telemetry arrives on a Message API topic rather than the device shadow —
 * see esp32.ino for why. Both devices must be in the same NETPIE *Group* —
 * the same project is not enough — or @msg traffic silently goes nowhere.
 */
const TOPIC_TELEMETRY = '@msg/data';
const TOPIC_COMMAND = '@msg/cmd';

export interface NetpieState {
  connection: ConnectionState;
  telemetry: Telemetry;
  /** Per-metric history, oldest first, for the sparklines. */
  history: Record<string, number[]>;
  /** Epoch ms of the last message, or null if nothing has arrived. */
  lastSeen: number | null;
  /** True once the device has gone quiet for longer than STALE_AFTER_MS. */
  stale: boolean;
  send: (command: Command) => void;
}

/** Metrics worth keeping a history of. */
const TRACKED = ['t', 'h', 'pitch', 'roll', 'vib'] as const;

function appendSample(
  previous: Record<string, number[]>,
  update: Telemetry,
): Record<string, number[]> {
  const next: Record<string, number[]> = { ...previous };

  for (const key of TRACKED) {
    const value = update[key];
    if (typeof value !== 'number') continue;

    const series = [...(previous[key] ?? []), value];
    next[key] = series.slice(-HISTORY_LENGTH);
  }
  return next;
}

/**
 * Message API payloads arrive flat; a shadow update would arrive wrapped as
 * { data: { ... } }. Accept either, so switching transport does not break the
 * dashboard.
 */
function unwrap(payload: unknown): Telemetry | null {
  if (typeof payload !== 'object' || payload === null) return null;

  const record = payload as Record<string, unknown>;
  const body = typeof record.data === 'object' && record.data !== null
    ? (record.data as Record<string, unknown>)
    : record;

  return body as Telemetry;
}

/**
 * Synthetic telemetry for NEXT_PUBLIC_DEMO=1.
 *
 * Two jobs: building the interface before the hardware exists, and having
 * something to present if the venue's WiFi fails during the demo. It walks a
 * plausible room, and knocks the device about every 40 seconds so the alarm
 * path is visible without anyone shaking the board.
 */
function demoFrame(tick: number): Telemetry {
  const shaking = tick % 40 > 34;
  const wobble = (scale: number, phase: number) =>
    Math.sin(tick / 9 + phase) * scale;

  return {
    type: 'D',
    t: Number((26.5 + wobble(1.4, 0)).toFixed(1)),
    h: Math.round(58 + wobble(5, 1.3)),
    pitch: Number((wobble(2.5, 2.1) + (shaking ? 34 : 0)).toFixed(1)),
    roll: Number((wobble(1.8, 0.7)).toFixed(1)),
    vib: Number((shaking ? 0.22 + Math.random() * 0.1 : 0.01 + Math.random() * 0.03).toFixed(2)),
    alarm: shaking ? 1 : 0,
    relay: shaking || 26.5 + wobble(1.4, 0) > 28 ? 1 : 0,
  };
}

export function useNetpie(): NetpieState {
  const [connection, setConnection] = useState<ConnectionState>('connecting');
  const [telemetry, setTelemetry] = useState<Telemetry>({});
  const [history, setHistory] = useState<Record<string, number[]>>({});
  const [lastSeen, setLastSeen] = useState<number | null>(null);
  const [stale, setStale] = useState(false);

  const clientRef = useRef<MqttClient | null>(null);

  useEffect(() => {
    if (process.env.NEXT_PUBLIC_DEMO === '1') {
      setConnection('online');
      let tick = 0;
      const timer = window.setInterval(() => {
        const update = demoFrame(tick++);
        setTelemetry((current) => ({ ...current, ...update, fw: '0.1.0', up: tick }));
        setLastSeen(Date.now());
        setStale(false);
        setHistory((current) => appendSample(current, update));
      }, 1000);
      return () => window.clearInterval(timer);
    }

    const url = process.env.NEXT_PUBLIC_NETPIE_URL;
    const clientId = process.env.NEXT_PUBLIC_NETPIE_CLIENT_ID;
    const username = process.env.NEXT_PUBLIC_NETPIE_TOKEN;
    const password = process.env.NEXT_PUBLIC_NETPIE_SECRET;

    if (!url || !clientId || !username || !password) {
      // Missing configuration is a setup mistake, not a runtime condition —
      // say so loudly rather than sitting on "connecting" forever.
      console.error('NETPIE credentials missing — copy .env.local.example');
      setConnection('offline');
      return;
    }

    const client = mqtt.connect(url, {
      clientId,
      username,
      password,
      reconnectPeriod: 2000,
      clean: true,
    });
    clientRef.current = client;

    client.on('connect', () => {
      setConnection('online');
      client.subscribe(TOPIC_TELEMETRY);
    });
    client.on('reconnect', () => setConnection('connecting'));
    client.on('close', () => setConnection('offline'));
    client.on('error', (error) => console.error('mqtt', error));

    client.on('message', (_topic, raw) => {
      let parsed: unknown;
      try {
        parsed = JSON.parse(raw.toString());
      } catch {
        return;
      }

      const update = unwrap(parsed);
      if (!update) return;

      setTelemetry((current) => ({ ...current, ...update }));
      setLastSeen(Date.now());
      setStale(false);

      // Status frames carry no measurements; adding them to the history would
      // duplicate the previous point and flatten the sparklines.
      if (update.type !== 'S') {
        setHistory((current) => appendSample(current, update));
      }
    });

    return () => {
      client.end(true);
      clientRef.current = null;
    };
  }, []);

  // A connected broker says nothing about whether the device is still alive;
  // only the arrival of frames does.
  useEffect(() => {
    const timer = window.setInterval(() => {
      setStale(lastSeen !== null && Date.now() - lastSeen > STALE_AFTER_MS);
    }, 1000);
    return () => window.clearInterval(timer);
  }, [lastSeen]);

  const send = useCallback((command: Command) => {
    const client = clientRef.current;
    if (!client?.connected) return;
    client.publish(TOPIC_COMMAND, JSON.stringify(command));
  }, []);

  return { connection, telemetry, history, lastSeen, stale, send };
}
