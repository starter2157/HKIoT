interface Props {
  alarm: boolean;
  stale: boolean;
  lastSeen: number | null;
}

/**
 * The dominant element on the page.
 *
 * Status never rides on colour alone: every state ships an icon and a worded
 * headline, so it survives colourblindness, greyscale print and forced-colours
 * mode. The colours themselves are the reserved status palette, which is kept
 * distinct from the series hues so a state can never impersonate a measurement.
 */
export default function StatusBanner({ alarm, stale, lastSeen }: Props) {
  // "Normal" is a claim about readings, so it needs readings behind it. Until
  // the first frame arrives there is nothing to be normal about.
  const waiting = lastSeen === null;
  const state = alarm ? 'alarm' : stale || waiting ? 'stale' : 'ok';

  const copy = {
    alarm: {
      headline: 'Alarm — abnormal motion detected',
      detail: 'The device raised this locally and has switched the relay on.',
    },
    stale: {
      headline: 'No recent data',
      detail: lastSeen
        ? `Last reading ${Math.round((Date.now() - lastSeen) / 1000)} seconds ago.`
        : 'Nothing has arrived since this page was opened.',
    },
    ok: {
      headline: 'Normal',
      detail: 'Readings are within limits.',
    },
  }[state];

  return (
    <section className="banner" data-state={state} aria-live="polite">
      <span className="glyph" aria-hidden="true">
        {state === 'alarm' ? <AlarmGlyph /> : state === 'stale' ? <StaleGlyph /> : <OkGlyph />}
      </span>
      <div>
        <h2 className="headline">{copy.headline}</h2>
        <p className="detail">{copy.detail}</p>
      </div>
    </section>
  );
}

function AlarmGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <path
        d="M11 2.5 20.5 19H1.5L11 2.5Z"
        stroke="currentColor"
        strokeWidth="1.8"
        strokeLinejoin="round"
      />
      <path d="M11 8.5v4.5" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" />
      <circle cx="11" cy="16" r="1.1" fill="currentColor" />
    </svg>
  );
}

function StaleGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <circle cx="11" cy="11" r="8.5" stroke="currentColor" strokeWidth="1.8" />
      <path
        d="M11 6v5.5l3.5 2"
        stroke="currentColor"
        strokeWidth="1.8"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

function OkGlyph() {
  return (
    <svg width="22" height="22" viewBox="0 0 22 22" fill="none">
      <circle cx="11" cy="11" r="8.5" stroke="currentColor" strokeWidth="1.8" />
      <path
        d="m7 11.3 2.8 2.7L15 8.5"
        stroke="currentColor"
        strokeWidth="1.8"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}
