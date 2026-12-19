import { ChartLine, Gauge } from "lucide-react";
import { useEffect, useMemo, useState } from "react";
import { dateTime, dayText, durationText, time } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT, type Lang } from "@/lib/i18n";
import { axisRange, bar, lineData, type SensorHistory } from "@/lib/pressure";
import type { Device } from "@/lib/types";
import { cn } from "@/lib/utils";
import { Chart } from "@/components/Chart";
import { EmptyState, StatCard } from "@/components/Kit";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

type Range = "1h" | "24h" | "7d" | "30d" | "365d";
const SECONDS: Record<Range, number> = { "1h": 3600, "24h": 86400, "7d": 7 * 86400, "30d": 30 * 86400, "365d": 365 * 86400 };

/** Tooltip as DOM nodes: zone names come from the controller and must not be parsed as HTML. */
function tooltip(h: SensorHistory, ms: number, lang: Lang, minmax: (lo: string, hi: string) => string): HTMLElement | string {
  const s = ms / 1000;
  const p = h.points.find((x) => x[0] === s);
  if (!p) return "";
  const box = document.createElement("div");
  const line = (text: string, strong = false) => {
    const el = document.createElement(strong ? "strong" : "div");
    el.textContent = text;
    el.style.display = "block";
    box.append(el);
  };
  line(bar(p[1], lang), true);
  line(minmax(bar(p[2], lang), bar(p[3], lang)));
  const zones = h.watering.filter((b) => b.from < s + h.step && b.to > s).map((b) => b.name);
  if (zones.length) line([...new Set(zones)].join(", "));
  line(dateTime(s, lang));
  return box;
}

function chartOption(h: SensorHistory, name: string, lang: Lang, minmax: (lo: string, hi: string) => string) {
  const long = h.to - h.from > 2 * 86400;
  const [min, max, interval] = axisRange(h.points);
  const label = (ms: number) => long
    ? new Intl.DateTimeFormat(lang === "pl" ? "pl-PL" : "en-GB", { day: "numeric", month: "short" }).format(new Date(ms))
    : time(ms / 1000, lang);
  return {
    xAxis: { type: "time" as const, min: h.from * 1000, max: h.to * 1000, ...(long && { minInterval: 86400000 }), axisLabel: { formatter: label } },
    yAxis: { type: "value" as const, min, max, interval, axisLabel: { formatter: (v: number) => bar(Math.round(v * 1000), lang) } },
    tooltip: {
      axisPointer: { type: "line" as const },
      formatter: (ps: unknown) => tooltip(h, Number((ps as { value: [number, number] }[])[0]?.value[0]), lang, minmax),
    },
    series: [{
      name, type: "line" as const, data: lineData(h.points, h.step), lineStyle: { width: 2 },
      // A lone reading between two gaps has no line to show it.
      showSymbol: h.points.length < 3, symbolSize: 8, connectNulls: false,
      markArea: { silent: true, data: h.watering.map((b): [{ xAxis: number }, { xAxis: number }] => [{ xAxis: b.from * 1000 }, { xAxis: b.to * 1000 }]) },
    }],
  };
}

export function SensorsTab({ d }: { d: Device }) {
  const { t, tr, lang } = useT();
  const sensors = d.sensors ?? [];
  const [sel, setSel] = useState("");
  const [range, setRange] = useState<Range>("24h");
  const [end, setEnd] = useState(() => Math.floor(Date.now() / 1000));
  const now = () => setEnd(Math.floor(Date.now() / 1000));
  useEffect(() => {
    const id = setInterval(now, 60000);
    return () => clearInterval(id);
  }, []);
  const cur = sensors.find((s) => String(s.id) === sel) ?? sensors[0];
  const q = useApi<SensorHistory>(cur ? `devices/${d.device_id}/sensors/${cur.id}/history?t_from=${end - SECONDS[range]}&t_to=${end + 60}` : null);
  const h = q.data;
  const name = cur?.name ?? "";
  const opt = useMemo(() => h && chartOption(h, name, lang, (lo, hi) => t("sens.minmax", { lo, hi })), [h, name, lang, t]);
  if (!cur) return null;
  const first = h?.points[0]?.[0];
  return (
    <div className="grid gap-4">
      <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
        {sensors.map((s) => (
          <StatCard
            key={s.id}
            icon={Gauge}
            tone={s.state === "ok" ? "primary" : s.state === "waiting" || s.state === "off" ? "muted" : "warning"}
            label={s.name || `#${s.id}`}
            value={bar(s.mbar, lang)}
            sub={tr("sens.state", s.state)}
            wrapSub
          />
        ))}
      </div>
      <div className="flex flex-wrap items-center gap-3">
        <Tabs<Range>
          value={range}
          onChange={(r) => { setRange(r); now(); }}
          items={(Object.keys(SECONDS) as Range[]).map((r) => ({ value: r, label: t(`sens.range.${r}`) }))}
        />
        {sensors.length > 1 && (
          <Tabs value={String(cur.id)} onChange={setSel} items={sensors.map((s) => ({ value: String(s.id), label: s.name || `#${s.id}` }))} />
        )}
      </div>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{name}</CardTitle>
        </CardHeader>
        <CardContent className={cn("grid gap-2 transition-opacity", q.loading && "opacity-60")}>
          {h && opt && h.points.length > 0 ? (
            <>
              <Chart option={opt} series={3} label={`${name} · ${t("sens.table_note")}`} />
              <p className="text-xs text-muted-foreground">
                {h.watering.length > 0 && (
                  <>
                    <span className="mr-1.5 inline-block h-3 w-4 rounded-sm bg-water/20 align-[-2px]" aria-hidden />
                    {t("sens.shaded")}{" "}
                  </>
                )}
                {t("sens.step", { s: durationText(h.step) })}
                {first && first > h.from + 2 * h.step && ` ${t("sens.since", { d: `${dayText(new Date(first * 1000), lang)}, ${time(first, lang)}` })}`}
              </p>
            </>
          ) : (
            h && <EmptyState icon={ChartLine} title={t("sens.empty")} hint={t("sens.empty_hint")} />
          )}
        </CardContent>
      </Card>
      {h && h.zones.length > 0 && (
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("sens.by_zone")}</CardTitle>
          </CardHeader>
          <CardContent>
            <Table>
              <THead>
                <TR>
                  <TH>{t("common.zone")}</TH>
                  <TH className="text-right">{t("sens.avg")}</TH>
                  <TH className="text-right">{t("sens.min")}</TH>
                  <TH className="text-right">{t("sens.max")}</TH>
                  <TH className="text-right">{t("sens.measured")}</TH>
                </TR>
              </THead>
              <TBody>
                {h.zones.map((z) => (
                  <TR key={z.zone_id}>
                    <TD className="font-medium">{z.zone_id ? z.name : t("sens.closed")}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{bar(z.avg, lang)}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{bar(z.min, lang)}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{bar(z.max, lang)}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{durationText(z.minutes * 60)}</TD>
                  </TR>
                ))}
              </TBody>
            </Table>
          </CardContent>
        </Card>
      )}
    </div>
  );
}
