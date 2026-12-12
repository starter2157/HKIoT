import type { Telemetry } from '@/lib/types';

interface Props {
  telemetry: Telemetry;
  stale: boolean;
  lastSeen: number | null;
}

type Tone = 'alarm' | 'warn' | 'stale' | 'info' | 'ok';

interface Message {
  tone: Tone;
  headline: string;
  detail: string;
}

/** Turn what the box reports into one sentence a person can act on. */
function describe({ telemetry: t, stale, lastSeen }: Props): Message {
  // "Locked and secure" is a claim about the box, so it needs a box behind
  // it. Until the first frame arrives there is nothing to claim.
  if (lastSeen === null) {
    return { tone: 'stale', headline: 'No recent data',
             detail: 'Nothing has arrived since this page was opened.' };
  }
  if (stale) {
    return { tone: 'stale', headline: 'No recent data',
             detail: `Last report ${Math.round((Date.now() - lastSeen) / 1000)} seconds ago.` };
  }

  const hot = t.hot === 1 ? ' The inside of the box is over 35 °C.' : '';

  switch (t.st) {
    case 'ALARM':
      return t.mute === 1
        ? { tone: 'warn', headline: 'Alarm silenced',
            detail: `Close the door and the box re-arms itself after 3 seconds.${hot}` }
        : { tone: 'alarm', headline: 'Tamper alarm — door opened while locked',
            detail: `The box is sounding the alarm on its own. Silence it, or unlock if this is you.${hot}` };
    case 'OPEN':
      return { tone: 'info', headline: 'Door open',
               detail: `It relocks by itself 3 seconds after the door closes.${hot}` };
    case 'UNLOCKED':
      return { tone: 'info', headline: 'Unlocked',
               detail: `Open the door within 30 seconds, or it locks again.${hot}` };
    case 'TEST':
      return { tone: 'info', headline: 'Test mode — automatic control paused',
               detail: 'Each part follows the buttons in Test each part. Sensors keep reporting, '
                     + 'but no alarm or delivery is decided. It ends by itself after 2 minutes without a click.' };
    case 'LOCKED':
      return t.parcel === 1
        ? { tone: hot ? 'warn' : 'ok', headline: 'Parcel waiting — locked and secure',
            detail: hot ? hot.trim() : 'Unlock when you are ready to collect it.' }
        : { tone: hot ? 'warn' : 'ok', headline: 'Locked — box empty',
            detail: hot ? hot.trim() : 'Waiting for a delivery.' };
    default:
      return { tone: 'stale', headline: 'Starting up',
               detail: 'The box arms itself once it has seen the door shut.' };
  }
}

/**
 * The dominant element on the page.
 *
 * Status never rides on colour alone: every state ships an icon and a worded
 * headline, so it survives colourblindness, greyscale print and forced-colours
 * mode. The colours themselves are the reserved status palette, kept distinct
 * from the series hues so a state can never impersonate a measurement.
 */
export default function StatusBanner(props: Props) {
  const { tone, headline, detail } = describe(props);

  return (
    <section className="banner" data-state={tone} aria-live="polite">
      <span className="glyph" aria-hidden="true">
        {tone === 'alarm' || tone === 'warn' ? <AlarmGlyph />
          : tone === 'stale' ? <StaleGlyph />
          : tone === 'info' ? <InfoGlyph />
          : <OkGlyph />}
      </span>
      <div>
        <h2 className="headline">{headline}</h2>
        <p className="detail">{detail}</p>
      </div>
    </section>
  );
}

function AlarmGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <path d="M11 2.5 20.5 19H1.5L11 2.5Z" stroke="currentColor" strokeWidth="1.8"
            strokeLinejoin="round" />
      <path d="M11 8.5v4.5" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" />
      <circle cx="11" cy="16" r="1.1" fill="currentColor" />
    </svg>
  );
}

function StaleGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <circle cx="11" cy="11" r="8.5" stroke="currentColor" strokeWidth="1.8" />
      <path d="M11 6v5.5l3.5 2" stroke="currentColor" strokeWidth="1.8"
            strokeLinecap="round" strokeLinejoin="round" />
    </svg>
  );
}

function InfoGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <circle cx="11" cy="11" r="8.5" stroke="currentColor" strokeWidth="1.8" />
      <path d="M11 10v5.5" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" />
      <circle cx="11" cy="6.8" r="1.1" fill="currentColor" />
    </svg>
  );
}

function OkGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <circle cx="11" cy="11" r="8.5" stroke="currentColor" strokeWidth="1.8" />
      <path d="m7 11.3 2.8 2.7L15 8.5" stroke="currentColor" strokeWidth="1.8"
            strokeLinecap="round" strokeLinejoin="round" />
    </svg>
  );
}
