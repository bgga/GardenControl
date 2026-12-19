import { describe, expect, it } from "vitest";
import { axisRange, freeInput, lineData, previewValue, quantity, withType, type SensorConfig, type SensorPoint } from "../sensors";

const p = (t: number, avg: number): SensorPoint => [t, avg, avg, avg];

describe("sensors: pressure in bars", () => {
  it("shows bars with two decimals", () => {
    expect(quantity(1.61, "bar", 2, "pl")).toBe("1,61 bar");
    expect(quantity(0, "bar", 2, "en")).toBe("0.00 bar");
    expect(quantity(null, "bar", 2, "pl")).toBe("—");
  });

  it("breaks the line where readings are missing", () => {
    expect(lineData([p(60, 3000), p(120, 3100), p(600, 2900)], 60, 1000)).toEqual([
      [60000, 3], [120000, 3.1], [180000, null], [600000, 2.9],
    ]);
    expect(lineData([], 60, 1000)).toEqual([]);
  });

  it("keeps the axis near the data without magnifying noise", () => {
    const [lo, hi] = axisRange([p(0, 1608), p(60, 1612)], 1000, 2);
    expect(lo).toBeLessThanOrEqual(1.4);
    expect(hi).toBeGreaterThanOrEqual(1.8);
    for (const pts of [[p(0, 0)], [p(0, 100), p(60, 5900)], [p(0, 15999), p(60, 2000)], [p(0, 250)], [p(0, 1900), p(60, 3310)]]) {
      const [a, b, step] = axisRange(pts, 1000, 2);
      expect(Math.abs((b - a) / step - Math.round((b - a) / step))).toBeLessThan(1e-9);
      expect((b - a) / step).toBeLessThanOrEqual(7);
      expect(a).toBeGreaterThanOrEqual(0);
      for (const x of pts) {
        expect(x[1] / 1000).toBeGreaterThanOrEqual(a);
        expect(x[1] / 1000).toBeLessThanOrEqual(b);
      }
    }
    expect(axisRange([], 1000, 2)).toEqual([0, 1, 0.2]);
  });
});

describe("sensors: any quantity", () => {
  it("shows the precision of the sensor and no negative zero", () => {
    expect(quantity(49.99375, "% VWC", 1, "pl")).toBe("50,0 % VWC");
    expect(quantity(-0.00625, "% VWC", 1, "en")).toBe("0.0 % VWC");
    expect(quantity(-5.25, "°C", 1, "pl")).toBe("-5,3 °C");
    expect(quantity(812.4, "W/m²", 0, "en")).toBe("812 W/m²");
  });

  it("follows values below zero and small ones", () => {
    for (const [values, decimals] of [[[-12.5, -3], 1], [[-1, 2], 1], [[0.98, 1.02], 2], [[6.9], 2], [[0, 1480], 0], [[0.00012, 0.00013], 4]] as [number[], number][]) {
      const [a, b, step] = axisRange(values.map((v, i) => p(i * 60, v)), 1, decimals);
      expect(a).toBeLessThanOrEqual(Math.min(...values));
      expect(b).toBeGreaterThanOrEqual(Math.max(...values));
      expect(Math.abs((b - a) / step - Math.round((b - a) / step))).toBeLessThan(1e-6);
      expect((b - a) / step).toBeLessThanOrEqual(7);
      if (Math.min(...values) >= 0) expect(a).toBeGreaterThanOrEqual(0);
    }
  });

  it("previews a scale as the firmware will apply it", () => {
    const soil: SensorConfig = { id: 2, name: "S", type: "soil_moisture", module: 2, channel: 2, value_4ma: 0, value_20ma: 100, offset: 0 };
    expect(previewValue(soil, 16000)).toBe(75);
    expect(previewValue({ ...soil, type: "generic_linear", value_4ma: 100, value_20ma: 0, offset: 2 }, 8000)).toBe(77);
    expect(previewValue({ ...soil, type: "soil_temperature", value_4ma: -30, value_20ma: 70 }, 8000)).toBe(-5);
    expect(previewValue({ ...soil, value_20ma: undefined }, 8000)).toBeNull();
    expect(previewValue(soil, 3599)).toBeNull(); // a broken wire is not a low value
    expect(previewValue(soil, 3600)).toBe(-2.5);
    const water: SensorConfig = { id: 1, name: "W", type: "pressure", module: 2, channel: 1, min_mbar: 0, max_mbar: 16000, offset_mbar: 20 };
    expect(previewValue(water, 8000)).toBe(4.02);
    expect(previewValue(water, 3900)).toBe(0); // never below the start of the scale
  });

  it("changes the type without leaving fields of the old one", () => {
    const water: SensorConfig = { id: 1, name: "W", type: "pressure", module: 2, channel: 3, min_mbar: 0, max_mbar: 16000, offset_mbar: 20, alarm_high: 6, alarm_hysteresis: 1, zones: [1] };
    const ph = withType(water, { type: "ph", unit: "pH", decimals: 2, example_4ma: 0, example_20ma: 14 });
    expect(ph).toEqual({ id: 1, name: "W", enabled: true, type: "ph", module: 2, channel: 3, value_4ma: 0, value_20ma: 14, offset: 0, unit: "pH", zones: [1] });
    const back = withType(ph, { type: "pressure", unit: "bar", decimals: 2, example_4ma: 0, example_20ma: 16 });
    expect(back).toEqual({ id: 1, name: "W", enabled: true, type: "pressure", module: 2, channel: 3, min_mbar: 0, max_mbar: 16000, offset_mbar: 0, zones: [1] });
  });

  it("offers the first free input", () => {
    const at = (module: number, channel: number) => ({ id: channel, name: "", type: "ph", module, channel });
    expect(freeInput([at(2, 1), at(2, 3)], [{ address: 2 }])).toEqual({ module: 2, channel: 2 });
    const full = Array.from({ length: 8 }, (_, i) => at(2, i + 1));
    expect(freeInput(full, [{ address: 2 }])).toBeNull();
    expect(freeInput(full, [{ address: 2 }, { address: 5 }])).toEqual({ module: 5, channel: 1 });
  });
});
