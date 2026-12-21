import { api, ApiError } from "./api";
import { store } from "./store";
import { durationText } from "./format";
import { tr, translate, type Key, type Lang } from "./i18n";
import type { CommandResult } from "./types";

export async function sendCommand(lang: Lang, deviceId: string, command: string, extra: Record<string, unknown> = {}) {
  try {
    const r = await api.post<CommandResult>(`devices/${deviceId}/commands`, { command, ...extra });
    const st = translate(lang, `cmd.status.${r.status}` as never);
    const reason = commandReason(lang, r.status, r.result);
    const zones = Object.fromEntries((store.get().devices.get(deviceId)?.zones ?? []).map((z) => [z.id, z.name ?? ""]));
    store.toast(r.status === "ok" || r.status === "duplicate" ? "ok" : r.status === "unconfirmed" ? "warn" : "error",
      translate(lang, "cmd.sent", { cmd: commandLabel(lang, command, extra, { zones }), status: st }) + (reason && ` (${reason})`));
    return r;
  } catch (e) {
    store.toast("error", errorText(lang, e));
    return null;
  }
}

/** STOP for every controller, also those the server cannot reach right now: an old state is no reason to skip one.
 * Returns the controllers that did not confirm, in words ("Ogród: sterownik był nieosiągalny"). */
export async function stopControllers(lang: Lang, list: { device_id: string; name: string }[]): Promise<string[]> {
  const results = await Promise.all(
    list.map(async (d) => {
      try {
        const r = await api.post<CommandResult>(`devices/${d.device_id}/commands`, { command: "stop" });
        if (r.status === "ok" || r.status === "duplicate") return "";
        return `${d.name}: ${commandReason(lang, r.status, r.result) || translate(lang, `cmd.status.${r.status}` as never)}`;
      } catch (e) {
        return `${d.name}: ${errorText(lang, e)}`;
      }
    }),
  );
  return results.filter(Boolean);
}

export interface CommandArgs { object_id?: number; duration_s?: number; mode?: string }
export interface ObjectNames { zones?: Record<number, string>; programs?: Record<number, string> }

/** A command in words: "Start sekcji: Trawnik · 10 min". Unknown commands keep their raw name. */
export function commandLabel(lang: Lang, command: string, args: CommandArgs = {}, names: ObjectNames = {}): string {
  const id = args.object_id ?? 0;
  const name = command.startsWith("program_") ? names.programs?.[id] : command.startsWith("zone_") ? names.zones?.[id] : undefined;
  const key = `cmd.name.${command}` as Key;
  const text = translate(lang, key, { name: name || `#${id}`, mode: tr(lang, "mode", args.mode) });
  if (text === key) return id ? `${command} #${id}` : command;
  return args.duration_s ? `${text} · ${durationText(args.duration_s)}` : text;
}

/** Why a command was not carried out, in words; empty when it was. Unknown codes are shown as they came. */
export function commandReason(lang: Lang, status: string, result: string): string {
  if (status === "ok" || status === "duplicate" || !result) return "";
  return tr(lang, "cmd.reason", result.split(":")[0]);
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
