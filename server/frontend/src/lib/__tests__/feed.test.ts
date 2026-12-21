import { afterEach, describe, expect, it, vi } from "vitest";
import swSource from "../../../public/sw.js?raw";
import { store } from "../store";
import type { Device, User } from "../types";

class FakeSocket {
  static last: FakeSocket;
  onopen = () => {};
  onclose = () => {};
  onmessage = (_: { data: string }) => {};
  constructor() {
    FakeSocket.last = this;
  }
  close() {}
  say(type: string, data: unknown) {
    this.onmessage({ data: JSON.stringify({ type, data }) });
  }
}

describe("live feed", () => {
  afterEach(() => vi.unstubAllGlobals());

  it("tells the pages when the alarm list changed and when the connection is back", () => {
    vi.stubGlobal("WebSocket", FakeSocket);
    vi.stubGlobal("location", { protocol: "http:", host: "gc" });
    store.setUser({ id: 1, username: "a", role: "admin", language: "pl" } as unknown as User, "csrf");
    const ticks = () => [store.get().eventTick, store.get().alarmTick];
    const hello = { devices: [{ device_id: "gc-a" } as Device] };
    const start = ticks();
    FakeSocket.last.say("hello", hello);
    expect(ticks()).toEqual(start); // the first list: nothing was missed
    expect(store.get().devicesLoaded).toBe(true);
    FakeSocket.last.say("alarms", {});
    expect(ticks()).toEqual([start[0], start[1] + 1]);
    FakeSocket.last.say("hello", hello);
    expect(ticks()).toEqual([start[0] + 1, start[1] + 2]);
    store.setUser(null, "");
  });
});

describe("service worker", () => {
  /** Runs the worker with a fake cache; returns what a request for `path` stored and answered. */
  async function request(path: string, response: Response) {
    const handlers: Record<string, (e: unknown) => void> = {};
    const stored: string[] = [];
    const caches = { match: async () => undefined, open: async () => ({ put: async (r: { url: string }) => void stored.push(r.url) }), keys: async () => [] };
    const self = { addEventListener: (n: string, f: (e: unknown) => void) => void (handlers[n] = f) };
    new Function("self", "caches", "fetch", "location", swSource)(self, caches, async () => response, { origin: "http://gc" });
    let answer: Promise<Response> | undefined;
    handlers.fetch({ request: { url: `http://gc${path}`, method: "GET", mode: "cors" }, respondWith: (p: Promise<Response>) => (answer = p) });
    const r = await answer;
    await new Promise((ok) => setTimeout(ok, 0));
    return { stored, status: r?.status };
  }
  const reply = (type: string, status = 200) => new Response("x", { status, headers: { "content-type": type } });

  it("keeps scripts, but never a page or an error under the name of a script", async () => {
    expect((await request("/assets/a.js", reply("text/javascript"))).stored).toHaveLength(1);
    expect((await request("/assets/a.js", reply("text/html; charset=utf-8"))).stored).toEqual([]);
    expect(await request("/assets/a.js", reply("application/json", 404))).toEqual({ stored: [], status: 404 });
  });

  it("stays out of the API", async () => {
    expect((await request("/api/devices", reply("application/json"))).status).toBeUndefined();
  });
});
