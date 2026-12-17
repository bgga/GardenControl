import { describe, expect, it } from "vitest";
import { ageStep, daysSince, liveState, type MapZone } from "../../pages/map/zones";
import type { Device } from "../types";

const zone: MapZone = { device_id: "gc-a", zone_id: 2, name: "Lawn", enabled: true, color: null, flow_lpm: null, area_m2: null, history: null, next: null, map_points: null };
const device = (p: object): Device => ({ link: { status: "online", state_age_s: 0 }, state: { phase: "idle" }, zones: [], ...p }) as unknown as Device;

describe("liveState", () => {
  it("shows watering only for the zone that waters", () => {
    const d = device({ state: { phase: "watering", zone_id: 2, remaining_s: 90 } });
    expect(liveState(zone, d)).toEqual({ state: "watering", remaining: 90 });
    expect(liveState({ ...zone, zone_id: 1 }, d).state).toBe("idle");
  });
  it("never shows the last report of an unreachable controller as current", () => {
    const d = device({ link: { status: "offline", state_age_s: 900 }, state: { phase: "watering", zone_id: 2, remaining_s: 90 } });
    expect(liveState(zone, d)).toEqual({ state: "offline", remaining: null });
    expect(liveState(zone, undefined).state).toBe("offline");
  });
  it("never shows an unknown output as idle (docs/SAFETY.md)", () => {
    expect(liveState(zone, device({ zones: [{ id: 2, output_state: "unknown" }] })).state).toBe("unknown");
    expect(liveState({ ...zone, enabled: false }, device({})).state).toBe("disabled");
  });
});

describe("last watering colours", () => {
  it("counts calendar days, not hours", () => {
    const now = new Date(2026, 11, 17, 0, 30);
    expect(daysSince(new Date(2026, 11, 16, 23, 50).getTime() / 1000, now)).toBe(1);
    expect(daysSince(new Date(2026, 11, 17, 0, 10).getTime() / 1000, now)).toBe(0);
    expect(daysSince(null, now)).toBeNull();
  });
  it("puts a zone without history into the last step", () => {
    expect([0, 1, 3, 4, null].map((d) => ageStep(d).key)).toEqual(["today", "yesterday", "days3", "older", "older"]);
  });
});
