// Watering-day rules and season of a program (ADR-047), as reported by firmware from 0.5.0-rc.6.
import { translate, type Lang } from "./i18n";
import type { ControllerConfig, Program, ProgramStep } from "./types";

/** Days in a month; February has 29, because a season may start or end on 29 February. */
export const daysInMonth = (month: number): number => new Date(Date.UTC(2028, month, 0)).getUTCDate();

/** "MM-DD" with the day shortened to the length of the month. */
export function monthDay(month: number, day: number): string {
  return `${String(month).padStart(2, "0")}-${String(Math.min(day, daysInMonth(month))).padStart(2, "0")}`;
}

export function monthName(month: number, lang: string): string {
  return new Date(Date.UTC(2028, month - 1, 1)).toLocaleDateString(lang === "pl" ? "pl-PL" : "en-GB", { month: "short", timeZone: "UTC" });
}

/** Watering days in words: "Pn Śr Pt", "co 3 dni od 17.12.2026", with the season when there is one. */
export function dayRuleText(p: Program, dayNames: string[], lang: Lang): string {
  const rule = p.day_rule ?? "weekdays";
  const text =
    rule === "interval"
      ? translate(lang, "cfg.every", { n: p.interval_days ?? "?", d: (p.interval_start ?? "").split("-").reverse().join(".") })
      : rule === "weekdays"
        ? p.weekdays.map((w) => dayNames[w - 1]).join(" ")
        : translate(lang, `cfg.rule.${rule}`);
  if (!p.season_from || !p.season_to) return text;
  const md = (s: string) => `${Number(s.slice(3))} ${monthName(Number(s.slice(0, 2)), lang)}`;
  return `${text} · ${md(p.season_from)} – ${md(p.season_to)}`;
}

/** Current month (1-12) in the controller's time zone; the browser may be in another one. */
export function controllerMonth(cfg: ControllerConfig, now = new Date()): number {
  const month = (timeZone?: string) => Number(new Intl.DateTimeFormat("en", { month: "numeric", timeZone }).format(now));
  try {
    return month(cfg.time?.tz_name || undefined);
  } catch {
    return month(); // zone name unknown to this browser
  }
}

/** Global and monthly adjustment of a program started in `month`, in percent (the zone adjustment comes on top). */
export function monthAdjustPct(cfg: ControllerConfig, month: number): number {
  return (cfg.adjust_pct * (cfg.adjust_monthly?.enabled ? cfg.adjust_monthly.pct[month - 1] : 100)) / 100;
}

/** Seconds a step waters when the program starts in `month`: mirrors adjusted_step_seconds() of the firmware (ADR-048). */
export function adjustedSeconds(cfg: ControllerConfig, step: ProgramStep, month: number): number {
  const z = cfg.zones.find((x) => x.id === step.zone_id);
  if (!z || !z.enabled) return 0;
  const m = cfg.adjust_monthly?.enabled ? cfg.adjust_monthly.pct[month - 1] : 100;
  return Math.min(z.max_s, Math.floor((step.duration_s * cfg.adjust_pct * (z.adjust_pct ?? 100) * m + 500000) / 1000000));
}
