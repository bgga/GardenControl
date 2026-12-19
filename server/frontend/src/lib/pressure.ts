// Pressure readings for charts and labels (ADR-055). The server sends millibars, the UI shows bars.
import { money } from "./format";
import type { Lang } from "./i18n";

export interface SensorView { id: number; name: string; state: string; mbar: number | null }
/** [time (s), average, minimum, maximum] of one step, millibars. */
export type PressurePoint = [number, number, number, number];
export interface WateringBand { zone_id: number; name: string; from: number; to: number }
export interface SensorHistory {
  step: number; from: number; to: number; points: PressurePoint[]; watering: WateringBand[];
  zones: { zone_id: number; name: string; avg: number; min: number; max: number; minutes: number }[];
}

export const bar = (mbar: number | null | undefined, lang: Lang): string =>
  mbar === null || mbar === undefined ? "—" : `${money(mbar / 1000, lang)} bar`;

/** Line data in bars. Steps without readings break the line: a gap is not a constant pressure. */
export function lineData(points: PressurePoint[], step: number): [number, number | null][] {
  const out: [number, number | null][] = [];
  points.forEach(([t, avg], i) => {
    if (i > 0 && t - points[i - 1][0] > 1.5 * step) out.push([(points[i - 1][0] + step) * 1000, null]);
    out.push([t * 1000, avg / 1000]);
  });
  return out;
}

/** Axis [min, max, interval] in bars: close to the data, so a slow drop is visible, but never so close that the noise
 *  of the reading looks like a change. Limits are multiples of the interval, so every label has the same distance. */
export function axisRange(points: PressurePoint[]): [number, number, number] {
  if (!points.length) return [0, 1, 0.2];
  const values = points.map((p) => p[1]);
  const lo = Math.min(...values), hi = Math.max(...values);
  const half = Math.max(hi - lo, 400) * 0.55, mid = (lo + hi) / 2;
  const from = Math.max(0, mid - half), to = Math.max(mid + half, from + 2 * half);
  const step = [100, 200, 500, 1000, 2000].find((s) => (to - from) / s <= 5) ?? 5000;
  return [(Math.floor(from / step) * step) / 1000, (Math.ceil(to / step) * step) / 1000, step / 1000];
}
