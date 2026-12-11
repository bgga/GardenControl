import { describe, expect, it } from "vitest";
import { duration, minutes, money, number } from "../format";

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
