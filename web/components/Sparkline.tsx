'use client';

import { useId, useState } from 'react';

const WIDTH = 240;
const HEIGHT = 48;
const PAD = 5;           /* room for the 8px current-value marker */

interface Props {
  data: number[];
  /** CSS custom property holding this metric's hue, e.g. 'var(--series-temp)'. */
  color: string;
  /** Names the series — a single-series chart needs no legend box. */
  label: string;
  unit: string;
  format: (value: number) => string;
}

/**
 * A single-series sparkline.
 *
 * One series, so no legend: the tile's label names it and the current value is
 * printed beside it. The line is de-emphasised and the current point carries
 * the accent, so the eye lands on "now" rather than on the whole trace.
 */
export default function Sparkline({ data, color, label, unit, format }: Props) {
  const [hover, setHover] = useState<number | null>(null);
  const clipId = useId();

  if (data.length < 2) {
    return (
      <svg
        className="spark"
        viewBox={`0 0 ${WIDTH} ${HEIGHT}`}
        role="img"
        aria-label={`${label}: not enough readings yet`}
      >
        <line
          x1={PAD}
          y1={HEIGHT / 2}
          x2={WIDTH - PAD}
          y2={HEIGHT / 2}
          stroke="var(--axis)"
          strokeWidth="1"
          strokeDasharray="2 4"
          vectorEffect="non-scaling-stroke"
        />
      </svg>
    );
  }

  const min = Math.min(...data);
  const max = Math.max(...data);
  /* A flat series would divide by zero; give it a band so it draws mid-height. */
  const span = max - min || 1;

  const x = (i: number) =>
    PAD + (i / (data.length - 1)) * (WIDTH - PAD * 2);
  const y = (v: number) =>
    HEIGHT - PAD - ((v - min) / span) * (HEIGHT - PAD * 2);

  const path = data.map((v, i) => `${i === 0 ? 'M' : 'L'}${x(i)},${y(v)}`).join(' ');

  const activeIndex = hover ?? data.length - 1;
  const activeValue = data[activeIndex];

  const handleMove = (event: React.PointerEvent<SVGSVGElement>) => {
    const box = event.currentTarget.getBoundingClientRect();
    const fraction = (event.clientX - box.left) / box.width;
    const index = Math.round(fraction * (data.length - 1));
    setHover(Math.min(Math.max(index, 0), data.length - 1));
  };

  return (
    <svg
      className="spark"
      viewBox={`0 0 ${WIDTH} ${HEIGHT}`}
      role="img"
      aria-label={`${label} over the last ${data.length} readings, now ${format(
        data[data.length - 1],
      )} ${unit}`}
      onPointerMove={handleMove}
      onPointerLeave={() => setHover(null)}
    >
      <clipPath id={clipId}>
        <rect x="0" y="0" width={WIDTH} height={HEIGHT} />
      </clipPath>

      <g clipPath={`url(#${clipId})`}>
        <path
          d={path}
          fill="none"
          stroke={color}
          strokeWidth="2"
          strokeOpacity="0.45"
          strokeLinecap="round"
          strokeLinejoin="round"
          vectorEffect="non-scaling-stroke"
        />

        {hover !== null && (
          <line
            x1={x(activeIndex)}
            y1={PAD - 3}
            x2={x(activeIndex)}
            y2={HEIGHT - PAD + 3}
            stroke="var(--axis)"
            strokeWidth="1"
            vectorEffect="non-scaling-stroke"
          />
        )}

        {/* 8px marker on the active point, ringed in the surface so it stays
            legible where it crosses the line. */}
        <circle
          cx={x(activeIndex)}
          cy={y(activeValue)}
          r="4"
          fill={color}
          stroke="var(--plane)"
          strokeWidth="2"
          vectorEffect="non-scaling-stroke"
        />
      </g>

      {hover !== null && (
        <text
          x={Math.min(Math.max(x(activeIndex), 24), WIDTH - 24)}
          y={PAD + 8}
          textAnchor="middle"
          fontSize="11"
          fontWeight="600"
          fill="var(--ink)"
        >
          {format(activeValue)}
        </text>
      )}
    </svg>
  );
}
