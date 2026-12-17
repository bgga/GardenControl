import type { Lang } from "./i18n";

export function duration(s: number | null | undefined): string {
  if (s === null || s === undefined) return "—";
  const v = Math.max(0, Math.round(s));
  const h = Math.floor(v / 3600), m = Math.floor((v % 3600) / 60), sec = v % 60;
  if (h) return `${h}:${String(m).padStart(2, "0")}:${String(sec).padStart(2, "0")}`;
  return `${m}:${String(sec).padStart(2, "0")}`;
}

/** Planned time in words: "10 min", "1 min 40 s", "1 h 20 min" (the same units in PL and EN). */
export function durationText(s: number | null | undefined): string {
  if (s === null || s === undefined) return "—";
  const v = Math.max(0, Math.round(s));
  const parts = [[Math.floor(v / 3600), "h"], [Math.floor((v % 3600) / 60), "min"], [v % 60, "s"]] as const;
  return parts.filter(([n]) => n > 0).map(([n, u]) => `${n} ${u}`).join(" ") || "0 s";
}

export function minutes(s: number, lang: Lang = "pl"): string {
  return number(s / 60, lang, s < 600 ? 1 : 0);
}

export function dateTime(utc: number | null | undefined, lang: Lang): string {
  if (!utc) return "—";
  return new Intl.DateTimeFormat(lang === "pl" ? "pl-PL" : "en-GB", { dateStyle: "short", timeStyle: "short" }).format(
    new Date(utc * 1000),
  );
}

export function time(utc: number, lang: Lang): string {
  return new Intl.DateTimeFormat(lang === "pl" ? "pl-PL" : "en-GB", { hour: "2-digit", minute: "2-digit" }).format(
    new Date(utc * 1000),
  );
}

/** Day heading: "dzisiaj", "jutro", "wczoraj", otherwise the weekday with the date. */
export function dayText(date: Date, lang: Lang, now = new Date()): string {
  const midnight = (d: Date) => Date.UTC(d.getFullYear(), d.getMonth(), d.getDate());
  const diff = Math.round((midnight(date) - midnight(now)) / 86400000);
  if (Math.abs(diff) <= 1) return new Intl.RelativeTimeFormat(lang, { numeric: "auto" }).format(diff, "day");
  return date.toLocaleDateString(lang === "pl" ? "pl-PL" : "en-GB", {
    weekday: "short", day: "numeric", month: "long", ...(date.getFullYear() !== now.getFullYear() && { year: "numeric" }),
  });
}

/** "dzisiaj, 10:29" - the day in words with the time. */
export function dayTime(utc: number, lang: Lang): string {
  return `${dayText(new Date(utc * 1000), lang)}, ${time(utc, lang)}`;
}

export function relative(utc: number | null | undefined, lang: Lang): string {
  if (!utc) return "—";
  const d = utc - Date.now() / 1000;
  const rtf = new Intl.RelativeTimeFormat(lang, { numeric: "auto" });
  const a = Math.abs(d);
  if (a < 60) return rtf.format(Math.round(d), "second");
  if (a < 3600) return rtf.format(Math.round(d / 60), "minute");
  if (a < 86400) return rtf.format(Math.round(d / 3600), "hour");
  return rtf.format(Math.round(d / 86400), "day");
}

/** Money amount with exactly two decimals (25,40 — never 25,4). */
export function money(v: number | null | undefined, lang: Lang): string {
  if (v === null || v === undefined) return "—";
  return new Intl.NumberFormat(lang === "pl" ? "pl-PL" : "en-GB", { minimumFractionDigits: 2, maximumFractionDigits: 2 }).format(v);
}

export function number(v: number | null | undefined, lang: Lang, digits = 1): string {
  if (v === null || v === undefined) return "—";
  return new Intl.NumberFormat(lang === "pl" ? "pl-PL" : "en-GB", { maximumFractionDigits: digits }).format(v);
}
