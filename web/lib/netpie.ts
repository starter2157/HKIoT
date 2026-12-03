'use client';

import mqtt, { MqttClient } from 'mqtt';
import { useCallback, useEffect, useRef, useState } from 'react';

import type { BoxEvent, Command, ConnectionState, Telemetry } from './types';

/** Samples kept per metric. At 1 Hz this is the last minute. */
const HISTORY_LENGTH = 60;

/** Events kept in the log, newest first. */
const EVENT_LOG_LENGTH = 30;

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
  /** Newest first. */
  events: BoxEvent[];
  /** Epoch ms of the last frame of any kind, or null if nothing has arrived. */
  lastSeen: number | null;
  /** True once the device has gone quiet for longer than STALE_AFTER_MS. */
  stale: boolean;
  send: (command: Command) => void;
}

/** Metrics worth keeping a history of. */
const TRACKED = ['t', 'h', 'dist', 'light'] as const;

function appendSample(
  previous: Record<string, number[]>,
  update: Telemetry,
): Record<string, number[]> {
  const next: Record<string, number[]> = { ...previous };

  for (const key of TRACKED) {
    const value = update[key];
    // A negative distance means "no echo", not a measurement; leaving it out
    // keeps the sparkline from diving to the floor every time.
    if (typeof value !== 'number' || value < 0) continue;

    next[key] = [...(previous[key] ?? []), value].slice(-HISTORY_LENGTH);
  }
  return next;
}

/**
 * Message API payloads arrive flat; a shadow update would arrive wrapped as
 * { data: { ... } }. Accept either, so switching transport does not break the
 * dashboard.
 */
function unwrap(payload: unknown): (Telemetry & { ev?: string }) | null {
  if (typeof payload !== 'object' || payload === null) return null;

  const record = payload as Record<string, unknown>;
  const body = typeof record.data === 'object' && record.data !== null
    ? (record.data as Record<string, unknown>)
    : record;

  return body as Telemetry & { ev?: string };
}

/* ---- demo mode ------------------------------------------------------------ */

interface DemoStep {
  frame: Telemetry;
  events: string[];
}

/**
 * Synthetic box for NEXT_PUBLIC_DEMO=1.
 *
 * Two jobs: building the interface without hardware, and having something to
 * present if the venue's WiFi fails. It plays the demo script on a 60-second
 * loop — a delivery, a break-in, the owner collecting — so every state and
 * every event shows up without anyone touching the box.
 */
function demoStep(tick: number): DemoStep {
  const s = tick % 60;
  const events: string[] = [];
  const at = (second: number, ev: string) => { if (s === second) events.push(ev); };

  at(8, 'delivered');
  at(20, 'tamper');
  at(25, 'silenced');
  at(31, 'locked');
  at(35, 'unlocked');
  at(38, 'opened');
  at(44, 'picked_up');
  at(47, 'locked');
  at(52, 'hot');

  const parcel = s >= 8 && s < 44;
  const doorOpen = (s >= 20 && s < 28) || (s >= 38 && s < 43);
  let st: Telemetry['st'] = 'LOCKED';
  if (s >= 20 && s < 31) st = 'ALARM';
  else if (s >= 35 && s < 38) st = 'UNLOCKED';
  else if (s >= 38 && s < 47) st = 'OPEN';

  const temp = s >= 50 ? 35.2 + (s - 50) * 0.1 : 31 + Math.sin(tick / 9) * 0.6;
  const jitter = () => (Math.random() - 0.5) * 0.4;

  return {
    events,
    frame: {
      type: 'D',
      st,
      parcel: parcel ? 1 : 0,
      dist: Number(((parcel ? 15.2 : 25.0) + jitter()).toFixed(1)),
      light: doorOpen ? 88 + Math.round(Math.random() * 6) : 6 + Math.round(Math.random() * 3),
      door: doorOpen ? 1 : 0,
      lock: st === 'LOCKED' || st === 'ALARM' ? 1 : 0,
      alarm: st === 'ALARM' ? 1 : 0,
      mute: st === 'ALARM' && s >= 25 ? 1 : 0,
      hot: temp > 35 ? 1 : 0,
      t: Number(temp.toFixed(1)),
      h: Math.round(56 + Math.sin(tick / 13) * 3),
    },
  };
}

/* ---- hook ----------------------------------------------------------------- */

export function useNetpie(): NetpieState {
  const [connection, setConnection] = useState<ConnectionState>('connecting');
  const [telemetry, setTelemetry] = useState<Telemetry>({});
  const [history, setHistory] = useState<Record<string, number[]>>({});
  const [events, setEvents] = useState<BoxEvent[]>([]);
  const [lastSeen, setLastSeen] = useState<number | null>(null);
  const [stale, setStale] = useState(false);

  const clientRef = useRef<MqttClient | null>(null);
  const eventId = useRef(0);

  const recordEvent = useCallback((ev: string) => {
    const entry: BoxEvent = { id: ++eventId.current, ev, at: Date.now() };
    setEvents((current) => [entry, ...current].slice(0, EVENT_LOG_LENGTH));
  }, []);

  useEffect(() => {
    if (process.env.NEXT_PUBLIC_DEMO === '1') {
      setConnection('online');
      setTelemetry((current) => ({ ...current, fw: 'demo', ldr_th: 50, empty: 25.0 }));
      let tick = 0;
      const timer = window.setInterval(() => {
        const { frame, events: fired } = demoStep(tick++);
        setTelemetry((current) => ({ ...current, ...frame, up: tick }));
        setHistory((current) => appendSample(current, frame));
        fired.forEach(recordEvent);
        setLastSeen(Date.now());
        setStale(false);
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

      setLastSeen(Date.now());
      setStale(false);

      // An event is a moment, not a reading: it goes to the log and must not
      // overwrite the box's state.
      if (update.type === 'E') {
        if (typeof update.ev === 'string') recordEvent(update.ev);
        return;
      }

      setTelemetry((current) => ({ ...current, ...update }));

      // Status frames carry settings, not measurements; adding them to the
      // history would duplicate the previous point and flatten the sparklines.
      if (update.type === 'D') {
        setHistory((current) => appendSample(current, update));
      }
    });

    return () => {
      client.end(true);
      clientRef.current = null;
    };
  }, [recordEvent]);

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

  return { connection, telemetry, history, events, lastSeen, stale, send };
}
