import { describe, expect, it } from "vitest";
import { adjustedSeconds, controllerMonth, dayRuleText, daysInMonth, monthAdjustPct, monthDay } from "../schedule";
import type { ControllerConfig, Program } from "../types";

const days = ["Pn", "Wt", "Śr", "Cz", "Pt", "So", "Nd"];
const prog = (p: Partial<Program>): Program => ({ id: 1, name: "P", enabled: true, weekdays: [1, 3], start_times: ["06:00"], steps: [], ...p });

describe("dayRuleText", () => {
  it("names the weekdays of older firmware", () => {
    expect(dayRuleText(prog({}), days, "pl")).toBe("Pn Śr");
  });
  it("describes the interval with its first day", () => {
    expect(dayRuleText(prog({ day_rule: "interval", interval_days: 3, interval_start: "2026-12-17" }), days, "pl")).toBe("co 3 dni od 17.12.2026");
  });
  it("adds the season", () => {
    const text = dayRuleText(prog({ day_rule: "odd", season_from: "05-01", season_to: "09-30" }), days, "pl");
    expect(text).toBe("dni nieparzyste · 1 maj – 30 wrz");
  });
});

describe("monthDay", () => {
  it("shortens the day to the length of the month and keeps 29 February", () => {
    expect(monthDay(4, 31)).toBe("04-30");
    expect(monthDay(2, 31)).toBe("02-29");
    expect(daysInMonth(12)).toBe(31);
  });
});

describe("adjustments (ADR-048)", () => {
  const zone = { id: 1, name: "A", type: "sprinkler" as const, output: { driver: "local", channel: 1 }, enabled: true, default_s: 600, max_s: 1200, adjust_pct: 120 };
  const cfg: ControllerConfig = {
    adjust_pct: 90, adjust_monthly: { enabled: true, pct: [100, 100, 30, 50, 80, 100, 110, 120, 90, 60, 100, 50] },
    zones: [zone, { ...zone, id: 2, enabled: false }], programs: [], time: { tz_name: "Europe/Warsaw" },
  };
  it("multiplies global, month and zone, then clamps to the zone maximum", () => {
    expect(monthAdjustPct(cfg, 12)).toBe(45);
    expect(adjustedSeconds(cfg, { zone_id: 1, duration_s: 600 }, 12)).toBe(324);
    expect(adjustedSeconds(cfg, { zone_id: 1, duration_s: 1100 }, 8)).toBe(1200);
  });
  it("counts nothing for a disabled or missing zone and 100% for older firmware", () => {
    expect(adjustedSeconds(cfg, { zone_id: 2, duration_s: 600 }, 1)).toBe(0);
    expect(adjustedSeconds(cfg, { zone_id: 7, duration_s: 600 }, 1)).toBe(0);
    const old = { ...cfg, adjust_pct: 100, adjust_monthly: undefined, zones: [{ ...zone, adjust_pct: undefined }] };
    expect(adjustedSeconds(old, { zone_id: 1, duration_s: 600 }, 3)).toBe(600);
  });
  it("takes the month from the controller's time zone", () => {
    const newYear = new Date("2026-12-31T23:30:00Z");
    expect(controllerMonth(cfg, newYear)).toBe(1);
    expect(controllerMonth({ ...cfg, time: { tz_name: "UTC" } }, newYear)).toBe(12);
    expect(controllerMonth({ ...cfg, time: { tz_name: "No/Such_Zone" } }, newYear)).toBeGreaterThan(0);
  });
});
