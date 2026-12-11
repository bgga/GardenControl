import { describe, expect, it } from "vitest";
import { store } from "../store";
import type { Device } from "../types";

const dev = (device_id: string, name = device_id) => ({ device_id, name, adopted: true }) as Device;

describe("device store", () => {
  it("keeps device ids from the network out of Object.prototype keys", () => {
    store.setDevices([dev("gc-a1", "Front")]);
    store.upsertDevice(dev("__proto__", "x"));
    store.upsertDevice(dev("constructor", "y"));
    const { devices } = store.get();
    expect(devices.get("gc-a1")?.name).toBe("Front");
    expect(devices.get("__proto__")?.name).toBe("x");
    expect(devices.get("constructor")?.name).toBe("y");
    expect(devices.get("toString")).toBeUndefined();
    expect(Object.getPrototypeOf({})).toBe(Object.prototype);
    expect(({} as Record<string, unknown>).name).toBeUndefined();
  });

  it("replaces the collection on every change (new identity for React selectors)", () => {
    store.setDevices([dev("gc-a1")]);
    const before = store.get().devices;
    store.upsertDevice(dev("gc-a2"));
    const after = store.get().devices;
    expect(after).not.toBe(before);
    expect(before.has("gc-a2")).toBe(false);
    expect([...after.keys()]).toEqual(["gc-a1", "gc-a2"]);
  });
});
