import { describe, expect, it } from "vitest";
import { axisRange, bar, lineData, type PressurePoint } from "../pressure";

const p = (t: number, avg: number): PressurePoint => [t, avg, avg, avg];

describe("pressure", () => {
  it("shows bars with two decimals", () => {
    expect(bar(1610, "pl")).toBe("1,61 bar");
    expect(bar(0, "en")).toBe("0.00 bar");
    expect(bar(null, "pl")).toBe("—");
  });

  it("breaks the line where readings are missing", () => {
    expect(lineData([p(60, 3000), p(120, 3100), p(600, 2900)], 60)).toEqual([
      [60000, 3], [120000, 3.1], [180000, null], [600000, 2.9],
    ]);
    expect(lineData([], 60)).toEqual([]);
  });

  it("keeps the axis near the data without magnifying noise", () => {
    const [lo, hi] = axisRange([p(0, 1608), p(60, 1612)]);
    expect(lo).toBeLessThanOrEqual(1.4);
    expect(hi).toBeGreaterThanOrEqual(1.8);
    for (const pts of [[p(0, 0)], [p(0, 100), p(60, 5900)], [p(0, 15999), p(60, 2000)], [p(0, 250)], [p(0, 1900), p(60, 3310)]]) {
      const [a, b, step] = axisRange(pts);
      expect(Math.abs((b - a) / step - Math.round((b - a) / step))).toBeLessThan(1e-9);
      expect((b - a) / step).toBeLessThanOrEqual(7);
      expect(a).toBeGreaterThanOrEqual(0);
      for (const x of pts) {
        expect(x[1] / 1000).toBeGreaterThanOrEqual(a);
        expect(x[1] / 1000).toBeLessThanOrEqual(b);
      }
    }
    expect(axisRange([])).toEqual([0, 1, 0.2]);
  });
});
