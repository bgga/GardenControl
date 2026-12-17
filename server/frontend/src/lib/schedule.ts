// Watering-day rules and season of a program (ADR-047), as reported by firmware from 0.5.0-rc.6.
import { translate, type Lang } from "./i18n";
import type { Program } from "./types";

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
