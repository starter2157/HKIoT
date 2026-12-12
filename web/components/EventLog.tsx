import type { BoxEvent } from '@/lib/types';

type Severity = 'critical' | 'warning' | 'good' | 'info';

/** What each event means to a person, and how loudly to say it. */
const EVENTS: Record<string, { label: string; severity: Severity }> = {
  delivered:  { label: 'Parcel delivered',               severity: 'good' },
  picked_up:  { label: 'Parcel collected',               severity: 'good' },
  tamper:     { label: 'Door forced while locked',       severity: 'critical' },
  silenced:   { label: 'Alarm silenced',                 severity: 'warning' },
  hot:        { label: 'Inside temperature over 35 °C',  severity: 'warning' },
  unlocked:   { label: 'Unlocked',                       severity: 'info' },
  opened:     { label: 'Door opened by the owner',       severity: 'info' },
  locked:     { label: 'Locked',                         severity: 'info' },
  calibrated: { label: 'Empty box measured',             severity: 'info' },
  test_start: { label: 'Test mode started',              severity: 'info' },
  test_end:   { label: 'Test mode ended — automatic again', severity: 'info' },
};

const time = (at: number) =>
  new Date(at).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });

/**
 * The box's history since this page opened, newest first.
 *
 * The severity colour is a dot beside a worded label, never the text colour,
 * so the meaning survives without the colour. Times are when each event
 * reached this page: the STM32 has no clock of its own.
 */
export default function EventLog({ events }: { events: BoxEvent[] }) {
  return (
    <section className="event-log" aria-labelledby="events-heading">
      <h2 id="events-heading">Events</h2>
      {events.length === 0 ? (
        <p className="empty">Nothing yet. Events appear here as they happen.</p>
      ) : (
        <ol>
          {events.map((e) => {
            const known = EVENTS[e.ev] ?? { label: e.ev, severity: 'info' as Severity };
            return (
              <li key={e.id} data-severity={known.severity}>
                <span className="dot" aria-hidden="true" />
                <span className="what">{known.label}</span>
                <time dateTime={new Date(e.at).toISOString()}>{time(e.at)}</time>
              </li>
            );
          })}
        </ol>
      )}
    </section>
  );
}
