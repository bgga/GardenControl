import { api, ApiError } from "./api";
import { store } from "./store";
import { translate, type Lang } from "./i18n";
import type { CommandResult } from "./types";

export async function sendCommand(lang: Lang, deviceId: string, command: string, extra: Record<string, unknown> = {}) {
  try {
    const r = await api.post<CommandResult>(`devices/${deviceId}/commands`, { command, ...extra });
    const st = translate(lang, `cmd.status.${r.status}` as never);
    const detail = r.status === "ok" || r.status === "duplicate" ? "" : ` (${r.result})`;
    store.toast(r.status === "ok" || r.status === "duplicate" ? "ok" : r.status === "unconfirmed" ? "warn" : "error",
      translate(lang, "cmd.sent", { cmd: command, status: st }) + detail);
    return r;
  } catch (e) {
    store.toast("error", errorText(lang, e));
    return null;
  }
}

export function errorText(lang: Lang, e: unknown): string {
  if (e instanceof ApiError) {
    if (e.status === 0) return translate(lang, "err.network");
    const k = `err.${e.code}`;
    const t = translate(lang, k as never);
    return t === k ? `${translate(lang, "common.error")}: ${e.code}` : t;
  }
  return translate(lang, "err.network");
}
