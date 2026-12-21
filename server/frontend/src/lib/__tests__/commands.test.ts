import { afterEach, describe, expect, it, vi } from "vitest";
import { ApiError } from "../api";
import { commandLabel, commandReason, errorText, stopControllers } from "../commands";

describe("stopControllers", () => {
  afterEach(() => vi.unstubAllGlobals());

  it("asks every controller and names those that did not confirm", async () => {
    const asked: string[] = [];
    vi.stubGlobal("fetch", async (url: string) => {
      asked.push(url);
      const body = url.includes("gc-b") ? { status: "failed", result: "device_unreachable" } : { status: "ok", result: "ok" };
      return new Response(JSON.stringify(body), { status: 200 });
    });
    const list = [{ device_id: "gc-a", name: "Front" }, { device_id: "gc-b", name: "Back" }];
    expect(await stopControllers("en", list)).toEqual(["Back: the controller was unreachable"]);
    expect(asked).toHaveLength(2);
  });
});

describe("errorText", () => {
  it("translates known server codes", () => {
    expect(errorText("pl", new ApiError(409, { error: "token_rejected" }))).toBe("Sterownik odrzucił token API");
    expect(errorText("en", new ApiError(409, { error: "token_rejected" }))).toBe("The controller rejected the API token");
  });

  it("falls back to a generic message with the raw code", () => {
    expect(errorText("en", new ApiError(500, { error: "something_new" }))).toContain("something_new");
  });

  it("reports network errors", () => {
    expect(errorText("pl", new ApiError(0, {}))).toBe(errorText("pl", new Error("x")));
  });
});

describe("commandLabel", () => {
  const names = { zones: { 2: "Trawnik" }, programs: { 1: "Poranny" } };
  it("names the zone or program and the time", () => {
    expect(commandLabel("pl", "zone_start", { object_id: 2, duration_s: 100 }, names)).toBe("Start sekcji: Trawnik · 1 min 40 s");
    expect(commandLabel("en", "program_start", { object_id: 1, duration_s: 0 }, names)).toBe("Start program: Poranny");
    expect(commandLabel("pl", "arm", { mode: "auto" })).toBe("Uzbrojenie: Automatyczny");
  });
  it("keeps the number of a removed zone and the raw name of an unknown command", () => {
    expect(commandLabel("pl", "zone_stop", { object_id: 9 }, names)).toBe("Zatrzymanie sekcji: #9");
    expect(commandLabel("pl", "something_new", { object_id: 3 })).toBe("something_new #3");
  });
});

describe("commandReason", () => {
  it("explains a refusal and stays empty for success", () => {
    expect(commandReason("pl", "ok", "ok")).toBe("");
    expect(commandReason("pl", "rejected", "disarmed")).toBe("sterownik był rozbrojony");
    expect(commandReason("en", "failed", "transport:MqttError")).toBe("MQTT connection error");
    expect(commandReason("en", "rejected", "new_code")).toBe("new_code");
  });
});
