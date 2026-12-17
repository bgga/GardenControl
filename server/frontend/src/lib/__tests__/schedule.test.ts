import { describe, expect, it } from "vitest";
import { dayRuleText, daysInMonth, monthDay } from "../schedule";
import type { Program } from "../types";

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
