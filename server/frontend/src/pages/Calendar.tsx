import { ChevronLeft, ChevronRight } from "lucide-react";
import { useMemo, useState } from "react";
import { duration, time } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { useStore } from "@/lib/store";
import { LoadError } from "@/components/LoadError";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { cn } from "@/lib/utils";

interface Planned { device_id: string; device_name: string; program: string; start_utc: number; duration_s: number; skipped_dst: boolean }
interface Run { device_id: string; zone_id: number; ended_utc: number; actual_s: number; reason: string }

function ymd(d: Date) {
  return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`;
}

export function CalendarPage() {
  const { t, lang } = useT();
  const devices = useStore((s) => s.devices);
  const zoneName = (dev: string, id: number) => devices.get(dev)?.zones.find((z) => z.id === id)?.name || `#${id}`;
  const [month, setMonth] = useState(() => {
    const n = new Date();
    return new Date(n.getFullYear(), n.getMonth(), 1);
  });
  const first = new Date(month);
  const startOffset = (first.getDay() + 6) % 7; // Monday first
  const gridStart = new Date(first.getFullYear(), first.getMonth(), 1 - startOffset);
  const gridEnd = new Date(gridStart.getFullYear(), gridStart.getMonth(), gridStart.getDate() + 42);
  const from = Math.floor(gridStart.getTime() / 1000), to = Math.floor(gridEnd.getTime() / 1000);
  const cal = useApi<{ planned: Planned[]; runs: Run[] }>(`calendar?t_from=${from}&t_to=${to}`, []);
  const byDay = useMemo(() => {
    const m: Record<string, { planned: Planned[]; runs: Run[] }> = {};
    for (const p of cal.data?.planned ?? []) (m[ymd(new Date(p.start_utc * 1000))] ??= { planned: [], runs: [] }).planned.push(p);
    for (const r of cal.data?.runs ?? []) (m[ymd(new Date(r.ended_utc * 1000))] ??= { planned: [], runs: [] }).runs.push(r);
    return m;
  }, [cal.data]);
  const days = Array.from({ length: 42 }, (_, i) => new Date(gridStart.getFullYear(), gridStart.getMonth(), gridStart.getDate() + i));
  const today = ymd(new Date());
  const fmt = new Intl.DateTimeFormat(lang === "pl" ? "pl-PL" : "en-GB", { month: "long", year: "numeric" });
  const wd = lang === "pl" ? ["Pn", "Wt", "Śr", "Cz", "Pt", "So", "Nd"] : ["Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"];
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-2">
        <h1 className="flex-1 text-2xl font-bold md:text-[1.75rem]">{t("cal.title")}</h1>
        <Button variant="outline" size="icon" onClick={() => setMonth(new Date(month.getFullYear(), month.getMonth() - 1, 1))} aria-label="prev">
          <ChevronLeft />
        </Button>
        <span className="w-40 text-center font-medium capitalize">{fmt.format(month)}</span>
        <Button variant="outline" size="icon" onClick={() => setMonth(new Date(month.getFullYear(), month.getMonth() + 1, 1))} aria-label="next">
          <ChevronRight />
        </Button>
      </div>
      <Alert>{t("cal.note")}</Alert>
      <LoadError q={cal} />
      <div className="flex gap-3 text-xs">
        <span className="flex items-center gap-1"><span className="size-2 rounded-full bg-info" /> {t("cal.planned")}</span>
        <span className="flex items-center gap-1"><span className="size-2 rounded-full bg-success" /> {t("cal.done")}</span>
      </div>
      <Card>
        <CardContent className="overflow-x-auto p-2">
          <div className="grid min-w-[42rem] grid-cols-7 gap-1">
            {wd.map((w) => (
              <div key={w} className="px-1 text-xs font-medium text-muted-foreground">{w}</div>
            ))}
            {days.map((d) => {
              const k = ymd(d);
              const e = byDay[k];
              const inMonth = d.getMonth() === month.getMonth();
              return (
                <div key={k} className={cn("min-h-24 rounded-lg border p-1.5 text-xs", !inMonth && "opacity-45", k === today && "border-primary bg-primary/5")}>
                  <div className={cn("mb-1 inline-flex size-6 items-center justify-center rounded-full font-semibold tabular-nums", k === today && "bg-primary text-primary-foreground")}>{d.getDate()}</div>
                  {e?.planned.map((p, i) => (
                    <div key={`p${i}`} className={cn("mb-0.5 truncate rounded-md bg-info/12 px-1.5 py-0.5 text-info", p.skipped_dst && "line-through")} title={`${p.device_name} · ${p.program} · ${duration(p.duration_s)}${p.skipped_dst ? " · " + t("cal.dst_skip") : ""}`}>
                      {time(p.start_utc, lang)} {p.program}
                    </div>
                  ))}
                  {e?.runs.slice(0, 4).map((r, i) => (
                    <div key={`r${i}`} className="mb-0.5 truncate rounded-md bg-success/12 px-1.5 py-0.5 tabular-nums text-success" title={`${r.device_id} · ${zoneName(r.device_id, r.zone_id)} · ${duration(r.actual_s)} · ${r.reason}`}>
                      {zoneName(r.device_id, r.zone_id)} · {duration(r.actual_s)}
                    </div>
                  ))}
                  {e && e.runs.length > 4 && <div className="text-muted-foreground">+{e.runs.length - 4}</div>}
                </div>
              );
            })}
          </div>
        </CardContent>
      </Card>
    </div>
  );
}
