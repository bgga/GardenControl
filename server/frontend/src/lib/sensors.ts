// Sensor readings for labels, charts and the editor (ADR-055, ADR-057). Live values come in the presentation unit of the
// sensor. History points come in the stored unit, `per_unit` of which make one presentation unit (pressure: millibars).
import type { Lang } from "./i18n";

export interface SensorView {
  id: number; name: string; state: string; type: string; unit: string; decimals: number;
  quality: "good" | "limit" | "none"; value: number | null; current_ua: number | null; alarm: "low" | "high" | null;
  zones: { id: number; name: string }[]; // zones the sensor is assigned to, not the one that waters
  at: number | null; // when the last sample was taken (unix s)
}
/** [time (s), average, minimum, maximum] of one step, stored unit. */
export type SensorPoint = [number, number, number, number];
export interface WateringBand { zone_id: number; name: string; from: number; to: number }
export interface SensorSeries { id: number; type: string; unit: string; from: number; to: number }
export interface SensorHistory {
  step: number; from: number; to: number; type: string; unit: string; per_unit: number;
  points: SensorPoint[]; limited: number[]; watering: WateringBand[];
  zones: { zone_id: number; name: string; avg: number; min: number; max: number; minutes: number }[];
  series_id: number | null; series: SensorSeries[];
}

/** One sensor of the controller configuration. The scale of a pressure is in millibars, of everything else in its unit. */
export interface SensorConfig {
  id: number; name: string; enabled?: boolean; type: string; module: number; channel: number;
  min_mbar?: number; max_mbar?: number; offset_mbar?: number;
  value_4ma?: number; value_20ma?: number; offset?: number; unit?: string;
  decimals?: number; filter_s?: number; max_age_s?: number;
  alarm_low?: number; alarm_high?: number; alarm_hysteresis?: number; zones?: number[];
}
/** Profile of a quantity as the firmware defines it (GET config, sensor_types). unit "" = given per sensor. */
export interface SensorType { type: string; unit: string; decimals: number; example_4ma: number; example_20ma: number }

const locale = (lang: Lang) => (lang === "pl" ? "pl-PL" : "en-GB");

/** "1,61 bar", "—" without a value. Adding 0 turns a rounded -0 into 0. */
export function quantity(v: number | null | undefined, unit: string, decimals: number, lang: Lang): string {
  if (v === null || v === undefined) return "—";
  const n = Number(v.toFixed(decimals)) + 0;
  return `${new Intl.NumberFormat(locale(lang), { minimumFractionDigits: decimals, maximumFractionDigits: decimals }).format(n)} ${unit}`;
}
export const reading = (s: SensorView, lang: Lang): string => quantity(s.value, s.unit, s.decimals, lang);

/** Line data in the presentation unit. Steps without readings break the line: a gap is not a constant value. */
export function lineData(points: SensorPoint[], step: number, perUnit: number): [number, number | null][] {
  const out: [number, number | null][] = [];
  points.forEach(([t, avg], i) => {
    if (i > 0 && t - points[i - 1][0] > 1.5 * step) out.push([(points[i - 1][0] + step) * 1000, null]);
    out.push([t * 1000, avg / perUnit]);
  });
  return out;
}

/** Axis [min, max, interval] in the presentation unit: close to the data, so a slow drop is visible, but never so close
 *  that the noise of the reading looks like a change (at least 40 times the last shown digit, 0.4 bar for a pressure).
 *  Limits are multiples of the interval, so every label has the same distance. The axis starts at 0 at the lowest unless
 *  there are negative values. */
export function axisRange(points: SensorPoint[], perUnit: number, decimals: number): [number, number, number] {
  if (!points.length) return [0, 1, 0.2];
  const values = points.map((p) => p[1] / perUnit);
  const lo = Math.min(...values), hi = Math.max(...values);
  const half = Math.max(hi - lo, 40 * 10 ** -decimals) * 0.55, mid = (lo + hi) / 2;
  const from = lo >= 0 ? Math.max(0, mid - half) : mid - half, to = Math.max(mid + half, from + 2 * half);
  const power = 10 ** Math.floor(Math.log10((to - from) / 5));
  const step = power * ([1, 2, 5].find((k) => (to - from) / (k * power) <= 5) ?? 10);
  const tidy = (v: number) => Number(v.toPrecision(12));
  return [tidy(Math.floor(from / step) * step), tidy(Math.ceil(to / step) * step), tidy(step)];
}

// ---- configuration editor ----------------------------------------------------------------------------------------
/** Keys of the scale and how many stored units make one presentation unit. */
export const scaleOf = (type: string) =>
  type === "pressure"
    ? ({ v4: "min_mbar", v20: "max_mbar", offset: "offset_mbar", per: 1000 } as const)
    : ({ v4: "value_4ma", v20: "value_20ma", offset: "offset", per: 1 } as const);

export const sensorUnit = (s: SensorConfig, types: SensorType[]): string => types.find((p) => p.type === s.type)?.unit || s.unit || "";

/** Below this the loop is broken or the sensor has no supply: no value, not a low one (kLoopOpenBelowUa). */
export const LOOP_OPEN_BELOW_UA = 3600;

/** Mirrors scale_current() in the firmware (display only); null while the scale is incomplete or without a signal. */
export function previewValue(s: SensorConfig, currentUa: number): number | null {
  const k = scaleOf(s.type), v4 = s[k.v4], v20 = s[k.v20];
  if (v4 === undefined || v20 === undefined || v4 === v20 || currentUa < LOOP_OPEN_BELOW_UA) return null;
  const v = v4 + ((Math.min(currentUa, 20000) - 4000) * (v20 - v4)) / 16000 + (s[k.offset] ?? 0);
  return (s.type === "pressure" ? Math.max(v, v4) : v) / k.per;
}

/** The sensor as another quantity: its place and name stay, scale, unit and alarm limits start from the profile. */
export function withType(s: SensorConfig, p: SensorType): SensorConfig {
  const k = scaleOf(p.type);
  return {
    id: s.id, name: s.name, enabled: s.enabled ?? true, type: p.type, module: s.module, channel: s.channel,
    [k.v4]: p.example_4ma * k.per, [k.v20]: p.example_20ma * k.per, [k.offset]: 0, ...(k.per === 1 && { unit: p.unit }),
    ...(s.zones && { zones: s.zones }), ...(s.filter_s !== undefined && { filter_s: s.filter_s }), ...(s.max_age_s !== undefined && { max_age_s: s.max_age_s }),
  };
}

/** First free input of the listed modules, in their order. */
export function freeInput(sensors: SensorConfig[], modules: { address: number }[]): { module: number; channel: number } | null {
  for (const m of modules)
    for (let channel = 1; channel <= 8; channel++)
      if (!sensors.some((s) => s.module === m.address && s.channel === channel)) return { module: m.address, channel };
  return null;
}
