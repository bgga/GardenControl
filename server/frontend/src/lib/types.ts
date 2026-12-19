import type { SensorConfig, SensorView } from "./sensors";

// Shapes returned by the GardenControl Server API (server/backend/gcserver/api.py, manager.summary).
export type Role = "admin" | "operator" | "viewer";
export interface User { id: number; username: string; role: Role; language: "pl" | "en" }

export type LinkStatus = "online" | "degraded" | "offline" | "unknown";
export type Channel = "up" | "down" | "unused";

export interface DeviceState {
  mode?: "disarmed" | "auto" | "manual" | "service" | "fault";
  phase?: "idle" | "preopen" | "watering" | "gap" | "postclose" | "soak";
  armed?: boolean;
  zone_id?: number;
  zone_name?: string;
  program_id?: number;
  remaining_s?: number;
  alarm?: boolean;
  alarms?: number;
  rain?: boolean;
  next_run?: string | null;
  uptime_s?: number;
  time_valid?: boolean;
  simulated?: boolean;
  revision?: number;
  source?: "mqtt" | "rest";
}

export interface ZoneView {
  id: number;
  name?: string;
  type?: string;
  enabled?: boolean;
  max_s?: number;
  default_s?: number;
  active?: boolean;
  output_state?: "off" | "on" | "unknown";
  remaining_s?: number;
  manual_duration_s?: number;
}

export interface DeviceAlarm { source: "device"; id: number; code: string; severity: string; active: boolean; acked: boolean; detail: string }

export interface Device {
  device_id: string;
  name: string;
  adopted: boolean;
  simulated: boolean;
  proto: number;
  fw_version: string;
  base_topic: string;
  rest_configured: boolean;
  rest_url: string;
  boot_id: string;
  hw_status: string;
  hil_report?: string;
  link: { status: LinkStatus; mqtt: Channel; rest: Channel; rest_error: string; state_age_s: number | null };
  state: DeviceState | null;
  zones: ZoneView[];
  programs: { id: number; running?: boolean; next_run?: string | null }[];
  alarms: DeviceAlarm[];
  sensors?: SensorView[]; // 4-20 mA transmitters on RS485 modules, firmware from 0.6.0-rc.3
  expected: { zone_id: number; since: number; until: number } | null;
  divergence: string | null;
  config: { reported_revision: number | null; draft: { status: string; base_revision: number } | null };
  synced_seq: number;
  last_seen: number | null;
  received_at?: number; // client-side: when this summary arrived (countdowns)
}

/** Seconds left of the current zone, extrapolated from the last report (display only). */
export function remainingNow(d: Device): number | null {
  const s = d.state;
  if (!s || s.phase !== "watering" || s.remaining_s === undefined) return null;
  const age = (d.link.state_age_s ?? 0) + (d.received_at ? (Date.now() - d.received_at) / 1000 : 0);
  return Math.max(0, Math.round(s.remaining_s - age));
}

export interface CommandResult {
  request_id: string;
  device_id: string;
  command: string;
  object_id: number;
  channel: string;
  status: "ok" | "duplicate" | "rejected" | "device_timeout" | "unconfirmed" | "failed";
  result: string;
}

export interface Notification { id: number; created_at: number; level: "info" | "warning" | "critical"; device_id: string; code: string; detail: string; read: boolean | number }

export interface ServerAlarm {
  id: number; device_id: string; source: "device" | "server"; code: string; severity: string; detail: string;
  device_alarm_id: number; active: number; acked: number; raised_at: number; cleared_at: number | null;
}

export interface Zone {
  id: number; name: string; description?: string; type: "sprinkler" | "drip" | "other";
  output: { driver: string; channel: number }; enabled: boolean; default_s: number; max_s: number;
  cycle_s?: number; soak_s?: number; // Cycle & Soak (ADR-042), cycle_s 0 = off
  adjust_pct?: number; // firmware from 0.5.0-rc.6 (ADR-048)
}
export interface ProgramStep { zone_id: number; duration_s: number }
export interface Program {
  id: number; name: string; enabled: boolean; weekdays: number[]; start_times: string[];
  steps: ProgramStep[];
  interleave?: boolean; // ADR-042
  // Firmware from 0.5.0-rc.6 (ADR-047); older controllers report only weekdays.
  day_rule?: DayRule; interval_days?: number; interval_start?: string; season_from?: string; season_to?: string;
}
export type DayRule = "weekdays" | "interval" | "odd" | "even";
export interface ControllerConfig {
  revision?: number; device_name?: string; language?: string; adjust_pct: number;
  adjust_monthly?: { enabled: boolean; pct: number[] };
  zones: Zone[]; programs: Program[];
  time?: { tz_name?: string };
  sensors?: SensorConfig[]; // firmware from 0.6.0-rc.3
  sensor_schema?: number; // 2 (firmware from 0.6.0-rc.5): any quantity, editable from the server (ADR-057)
  rs485?: { modules?: { address: number; name: string; enabled?: boolean }[] };
  limits?: { zone_max_s: number; cycle_max_s: number; gap_s: number; service_max_s: number };
  [k: string]: unknown;
}
