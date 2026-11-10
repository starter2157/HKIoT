/** One telemetry update, as it arrives from the device through NETPIE. */
export interface Telemetry {
  /** Frame type the bridge tagged this with: 'D' data, 'S' status. */
  type?: string;
  /** Temperature, degrees C. */
  t?: number;
  /** Relative humidity, percent. */
  h?: number;
  pitch?: number;
  roll?: number;
  /** Vibration magnitude, g. */
  vib?: number;
  alarm?: number;
  relay?: number;
  /** Firmware version, from an 'S' frame. */
  fw?: string;
  /** Device uptime in seconds, from an 'S' frame. */
  up?: number;
}

/** What the dashboard can ask the device to change. */
export interface Command {
  relay?: 0 | 1;
  mode?: 'auto' | 'manual';
  /** Setpoint, degrees C. */
  sp?: number;
}

export type ConnectionState = 'connecting' | 'online' | 'offline';

/** A fixed-length history of one metric, oldest first. */
export type Series = number[];
