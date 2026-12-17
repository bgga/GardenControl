import { describe, expect, it } from "vitest";
import { dayText, duration, durationText, minutes, money, number } from "../format";

describe("format", () => {
  it("formats durations", () => {
    expect(duration(null)).toBe("—");
    expect(duration(-5)).toBe("0:00");
    expect(duration(59.6)).toBe("1:00");
    expect(duration(61)).toBe("1:01");
    expect(duration(3600 + 2 * 60 + 3)).toBe("1:02:03");
  });

  it("formats numbers per language", () => {
    expect(number(1234.56, "en", 1)).toBe("1,234.6");
    expect(number(1234.56, "pl", 1).replace(/\s/g, " ")).toBe("1234,6");
    expect(number(undefined, "pl")).toBe("—");
    expect(money(25.4, "pl")).toBe("25,40");
    expect(money(1234.5, "en")).toBe("1,234.50");
    expect(money(null, "pl")).toBe("—");
  });

  it("shows minutes with a decimal only for short runs", () => {
    expect(minutes(90, "en")).toBe("1.5");
    expect(minutes(1800, "en")).toBe("30");
  });
});

describe("durationText", () => {
  it("uses only the units that are needed", () => {
    expect([0, 45, 100, 600, 4800, 3605].map(durationText)).toEqual(["0 s", "45 s", "1 min 40 s", "10 min", "1 h 20 min", "1 h 5 s"]);
    expect(durationText(undefined)).toBe("—");
  });
});

describe("dayText", () => {
  it("names today, tomorrow and yesterday by calendar day, other days by date", () => {
    const now = new Date(2026, 11, 17, 23, 50);
    expect(dayText(new Date(2026, 11, 17, 0, 5), "pl", now)).toBe("dzisiaj");
    expect(dayText(new Date(2026, 11, 18, 0, 5), "pl", now)).toBe("jutro");
    expect(dayText(new Date(2026, 11, 16, 12, 0), "en", now)).toBe("yesterday");
    expect(dayText(new Date(2026, 11, 24, 12, 0), "pl", now)).toContain("24 grudnia");
    expect(dayText(new Date(2027, 4, 1, 12, 0), "en", now)).toContain("2027");
  });
});
