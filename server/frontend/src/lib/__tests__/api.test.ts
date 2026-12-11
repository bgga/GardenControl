// Fetch wrapper: CSRF only on mutations, 401 handling, error codes from the server body.
import { afterEach, describe, expect, it, vi } from "vitest";
import { api, ApiError, setCsrf, setUnauthorizedHandler } from "../api";

function mockFetch(status: number, body: string) {
  const f = vi.fn(async (_url: string, _init: RequestInit) => new Response(body, { status }));
  vi.stubGlobal("fetch", f);
  return f;
}

afterEach(() => {
  vi.unstubAllGlobals();
  setCsrf("");
  setUnauthorizedHandler(() => {});
});

describe("api", () => {
  it("sends the CSRF header on mutations but not on GET", async () => {
    setCsrf("tok123");
    const f = mockFetch(200, "{}");
    await api.get("devices");
    await api.post("devices/x/commands", { command: "stop" });
    const getHeaders = f.mock.calls[0][1].headers as Record<string, string>;
    const postHeaders = f.mock.calls[1][1].headers as Record<string, string>;
    expect(getHeaders["X-CSRF-Token"]).toBeUndefined();
    expect(postHeaders["X-CSRF-Token"]).toBe("tok123");
    expect(f.mock.calls[1][0]).toBe("/api/devices/x/commands");
    expect(JSON.parse(String(f.mock.calls[1][1].body))).toEqual({ command: "stop" });
  });

  it("raises ApiError with the server's code", async () => {
    mockFetch(409, JSON.stringify({ error: "stale_base", reported_revision: 3 }));
    const e = (await api.post("devices/x/config/draft/apply").catch((x) => x)) as ApiError;
    expect(e).toBeInstanceOf(ApiError);
    expect(e.status).toBe(409);
    expect(e.code).toBe("stale_base");
    expect(e.body.reported_revision).toBe(3);
  });

  it("maps a non-JSON error body to http_<status>", async () => {
    mockFetch(502, "<html>bad gateway</html>");
    const e = (await api.get("weather").catch((x) => x)) as ApiError;
    expect(e.code).toBe("http_502");
  });

  it("calls the unauthorized handler on 401 except for login/setup", async () => {
    const h = vi.fn();
    setUnauthorizedHandler(h);
    mockFetch(401, JSON.stringify({ error: "unauthorized" }));
    await api.get("devices").catch(() => {});
    expect(h).toHaveBeenCalledTimes(1);
    await api.post("auth/login", { username: "a", password: "b" }).catch(() => {});
    expect(h).toHaveBeenCalledTimes(1);
  });
});
