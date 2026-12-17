// What the garden map knows about a zone: the server's record of past watering plus the live controller state.
import { remainingNow, type Device } from "@/lib/types";
import type { Point } from "@/lib/geometry";

export interface MapZone {
  device_id: string; zone_id: number; name: string; enabled: boolean; color: string | null; flow_lpm: number | null; area_m2: number | null;
  history: { last_utc: number; last_day_s: number; week_s: number } | null;
  next: { utc: number | null; program: string; seconds: number } | null;
  map_points: Point[] | null;
}

export const DEFAULT_COLOR = "#16a34a";
export const zoneKey = (z: Pick<MapZone, "device_id" | "zone_id">) => `${z.device_id}:${z.zone_id}`;

export type LiveState = "watering" | "offline" | "unknown" | "disabled" | "idle";

/** Live state of a zone. An unreachable controller is never shown as idle or watering: its last report may be old. */
export function liveState(z: MapZone, d: Device | undefined): { state: LiveState; remaining: number | null } {
  if (!d || d.link.status === "offline" || d.link.status === "unknown") return { state: "offline", remaining: null };
  if (d.state?.phase === "watering" && d.state.zone_id === z.zone_id) return { state: "watering", remaining: remainingNow(d) };
  if (d.zones.find((x) => x.id === z.zone_id)?.output_state === "unknown") return { state: "unknown", remaining: null };
  return { state: z.enabled ? "idle" : "disabled", remaining: null };
}

/** Age of the last watering in whole calendar days: 0 today, 1 yesterday, null never. */
export function daysSince(utc: number | null | undefined, now = new Date()): number | null {
  if (!utc) return null;
  const day = (d: Date) => Date.UTC(d.getFullYear(), d.getMonth(), d.getDate());
  return Math.max(0, Math.round((day(now) - day(new Date(utc * 1000))) / 86400000));
}

/** Steps of the "last watering" colouring, most recent first. */
export const AGE_STEPS = [
  { key: "today", max: 0, opacity: 0.75 },
  { key: "yesterday", max: 1, opacity: 0.5 },
  { key: "days3", max: 3, opacity: 0.3 },
  { key: "older", max: Infinity, opacity: 0.1 },
] as const;
export const ageStep = (days: number | null) => AGE_STEPS.find((s) => (days ?? Infinity) <= s.max)!;
