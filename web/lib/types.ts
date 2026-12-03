/** The box's lock state, as the STM32 names it in every data frame. */
export type LockState = 'LOCKED' | 'UNLOCKED' | 'OPEN' | 'ALARM';

/**
 * Everything the box reports, merged from its frames as they arrive:
 * 'D' data every second, 'S' status at boot, on a settings change and every
 * minute. Flags are 0 or 1 as they come off the wire.
 */
export interface Telemetry {
  type?: string;

  st?: LockState;
  parcel?: number;
  /** Distance from the ceiling sensor, cm; negative when there is no echo. */
  dist?: number;
  /** Light inside the box, 0-100 %. */
  light?: number;
  door?: number;
  lock?: number;
  alarm?: number;
  /** Alarm raised but silenced. */
  mute?: number;
  hot?: number;
  /** Temperature inside the box, degrees C. */
  t?: number;
  /** Relative humidity, percent. */
  h?: number;

  fw?: string;
  /** Device uptime in seconds. */
  up?: number;
  /** Light level above which the door counts as open, %. */
  ldr_th?: number;
  /** Calibrated empty-box distance, cm; negative until measured. */
  empty?: number;
}

/** One 'E' frame, stamped with the time it reached this page. */
export interface BoxEvent {
  id: number;
  ev: string;
  at: number;
}

/** What the dashboard can ask the box to do. */
export interface Command {
  unlock?: 1;
  lock?: 1;
  silence?: 1;
  cal?: 1;
  ldr_th?: number;
}

export type ConnectionState = 'connecting' | 'online' | 'offline';
