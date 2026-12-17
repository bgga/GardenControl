// Translation completeness: every backend error code has a PL and EN text, and both languages agree on placeholders.
// Sources are read through Vite (?raw, import.meta.glob), so no Node typings are needed.
import { describe, expect, it } from "vitest";
import { translate, tr, type Key } from "../i18n";
import src from "../i18n.ts?raw";

const backendSources = import.meta.glob<string>("../../../../backend/gcserver/*.py", {
  query: "?raw",
  import: "default",
  eager: true,
});
const [plPart, enPart] = src.split("const en");
const keysOf = (part: string) => new Set([...part.matchAll(/^\s+"([^"]+)":/gm)].map((m) => m[1]));
const placeholders = (s: string) => [...s.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort().join(",");

function backendErrorCodes(): string[] {
  const codes = new Set<string>();
  for (const py of Object.values(backendSources)) {
    for (const m of py.matchAll(/ApiError\(\d+, "([a-z0-9_]+)"/g)) codes.add(m[1]);
    for (const m of py.matchAll(/"error"\s*:\s*"([a-z0-9_]+)"/g)) codes.add(m[1]);
  }
  return [...codes].sort();
}

describe("i18n", () => {
  it("has the same keys in PL and EN", () => {
    expect([...keysOf(enPart)].sort()).toEqual([...keysOf(plPart)].sort());
  });

  it("uses the same placeholders in both languages", () => {
    for (const k of keysOf(plPart)) {
      expect(placeholders(translate("en", k as Key)), k).toBe(placeholders(translate("pl", k as Key)));
    }
  });

  it("has no empty translations", () => {
    for (const k of keysOf(plPart)) {
      expect(translate("pl", k as Key).trim(), `pl ${k}`).not.toBe("");
      expect(translate("en", k as Key).trim(), `en ${k}`).not.toBe("");
    }
  });

  it("translates every error code the backend can return", () => {
    const codes = backendErrorCodes();
    expect(codes.length).toBeGreaterThan(20);
    const missing = codes.filter((c) => !keysOf(plPart).has(`err.${c}`));
    expect(missing).toEqual([]);
  });

  it("names every command the backend accepts", () => {
    const protocol = Object.entries(backendSources).find(([p]) => p.endsWith("/protocol.py"))?.[1] ?? "";
    const table = protocol.slice(protocol.indexOf("\nCOMMANDS = {"), protocol.indexOf("\nMODES = "));
    const commands = [...table.matchAll(/^\s+"([a-z_]+)": \(/gm)].map((m) => m[1]);
    expect(commands.length).toBeGreaterThan(5);
    expect(commands.filter((c) => !keysOf(plPart).has(`cmd.name.${c}`))).toEqual([]);
  });

  it("substitutes variables and falls back to raw codes", () => {
    expect(translate("en", "cmd.sent" as Key, { cmd: "stop", status: "ok" })).not.toContain("{cmd}");
    expect(tr("pl", "mode", "no-such-mode")).toBe("no-such-mode");
    expect(tr("pl", "mode", null)).toBe("—");
  });
});
