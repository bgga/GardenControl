import { ChartLine, Droplet, Gauge, Sun, Thermometer, Waves, Wind, Zap, type LucideIcon } from "lucide-react";
import { useEffect, useMemo, useState } from "react";
import { dateTime, dayText, durationText, time } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT, type Lang } from "@/lib/i18n";
import { axisRange, lineData, quantity, reading, type SensorHistory, type SensorView } from "@/lib/sensors";
import type { Device } from "@/lib/types";
import { cn } from "@/lib/utils";
import { Chart } from "@/components/Chart";
import { EmptyState, StatCard, type Tone } from "@/components/Kit";
import { Loading, LoadError } from "@/components/LoadError";
import { Badge } from "@/components/ui/badge";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Field, Select } from "@/components/ui/input";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

type Range = "1h" | "24h" | "7d" | "30d" | "365d";
const SECONDS: Record<Range, number> = { "1h": 3600, "24h": 86400, "7d": 7 * 86400, "30d": 30 * 86400, "365d": 365 * 86400 };

const ICONS: Record<string, LucideIcon> = {
  soil_moisture: Droplet, air_humidity: Droplet, soil_temperature: Thermometer, air_temperature: Thermometer, wind_speed: Wind,
  water_level: Waves, solar_radiation: Sun, valve_current: Zap,
};

type Show = (v: number) => string;

/** Tooltip as DOM nodes: names and units come from the controller and must not be parsed as HTML. */
function tooltip(h: SensorHistory, ms: number, lang: Lang, show: Show, minmax: (lo: string, hi: string) => string, limited: string): HTMLElement | string {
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
  line(show(p[1]), true);
  line(minmax(show(p[2]), show(p[3])));
  if (h.limited.includes(s)) line(limited);
  const zones = h.watering.filter((b) => b.from < s + h.step && b.to > s).map((b) => b.name);
  if (zones.length) line([...new Set(zones)].join(", "));
  line(dateTime(s, lang));
  return box;
}

function chartOption(h: SensorHistory, name: string, decimals: number, lang: Lang, show: Show, minmax: (lo: string, hi: string) => string, limited: string) {
  const long = h.to - h.from > 2 * 86400;
  const [min, max, interval] = axisRange(h.points, h.per_unit, decimals);
  const label = (ms: number) => long
    ? new Intl.DateTimeFormat(lang === "pl" ? "pl-PL" : "en-GB", { day: "numeric", month: "short" }).format(new Date(ms))
    : time(ms / 1000, lang);
  // Labels as precise as their distance requires, never less precise than the values.
  const digits = Math.max(decimals, Math.min(6, Math.ceil(-Math.log10(interval) - 1e-9)));
  return {
    xAxis: { type: "time" as const, min: h.from * 1000, max: h.to * 1000, ...(long && { minInterval: 86400000 }), axisLabel: { formatter: label } },
    yAxis: { type: "value" as const, min, max, interval, axisLabel: { formatter: (v: number) => quantity(v, h.unit, digits, lang) } },
    tooltip: {
      axisPointer: { type: "line" as const },
      formatter: (ps: unknown) => tooltip(h, Number((ps as { value: [number, number] }[])[0]?.value[0]), lang, show, minmax, limited),
    },
    series: [{
      name, type: "line" as const, data: lineData(h.points, h.step, h.per_unit), lineStyle: { width: 2 },
      // A lone reading between two gaps has no line to show it.
      showSymbol: h.points.length < 3, symbolSize: 8, connectNulls: false,
      markArea: { silent: true, data: h.watering.map((b): [{ xAxis: number }, { xAxis: number }] => [{ xAxis: b.from * 1000 }, { xAxis: b.to * 1000 }]) },
    }],
  };
}

const tone = (s: SensorView): Tone =>
  s.alarm ? "warning" : s.quality === "good" ? "primary" : s.state === "waiting" || s.state === "off" ? "muted" : "warning";

export function SensorsTab({ d }: { d: Device }) {
  const { t, tr, lang } = useT();
  const sensors = d.sensors ?? [];
  const [sel, setSel] = useState("");
  const [range, setRange] = useState<Range>("24h");
  const [series, setSeries] = useState(0); // 0 = what the sensor measures now
  const [end, setEnd] = useState(() => Math.floor(Date.now() / 1000));
  const now = () => setEnd(Math.floor(Date.now() / 1000));
  useEffect(() => {
    const id = setInterval(now, 60000);
    return () => clearInterval(id);
  }, []);
  const cur = sensors.find((s) => String(s.id) === sel) ?? sensors[0];
  const q = useApi<SensorHistory>(
    cur ? `devices/${d.device_id}/sensors/${cur.id}/history?t_from=${end - SECONDS[range]}&t_to=${end + 60}&series=${series}` : null,
    [cur?.type, cur?.unit],
    `${cur?.id}/${cur?.type}/${cur?.unit}/${series}/${range}`, // the minutes that pass do not make it another chart
  );
  const h = q.data;
  const name = cur?.name ?? "";
  // An older series has no settings any more: two decimals suit every quantity.
  const decimals = cur && h && h.type === cur.type && h.unit === cur.unit ? cur.decimals : 2;
  const show: Show = (v) => quantity(h ? v / h.per_unit : v, h?.unit ?? "", decimals, lang);
  const opt = useMemo(
    () => h && chartOption(h, name, decimals, lang, (v) => quantity(v / h.per_unit, h.unit, decimals, lang), (lo, hi) => t("sens.minmax", { lo, hi }), t("sens.limited")),
    [h, name, decimals, lang, t],
  );
  if (!cur) return null;
  const first = h?.points[0]?.[0];
  const assigned = new Set(cur.zones.map((z) => z.id));
  // Earlier data of this sensor as another quantity or in another unit: shown apart, never on the same line.
  const others = h?.series.filter((s) => s.type !== cur.type || s.unit !== cur.unit) ?? [];
  return (
    <div className="grid gap-4">
      <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
        {sensors.map((s) => (
          <StatCard
            key={s.id}
            icon={ICONS[s.type] ?? Gauge}
            tone={tone(s)}
            label={s.name || `#${s.id}`}
            value={reading(s, lang)}
            sub={
              <>
                {s.alarm ? t(`sens.alarm.${s.alarm}`) : tr("sens.state", s.state)}
                {s.quality === "none" && s.at && <div>{t("sens.last", { at: dateTime(s.at, lang) })}</div>}
                {s.zones.length > 0 && <div>{t("sens.assigned", { zones: s.zones.map((z) => z.name || `#${z.id}`).join(", ") })}</div>}
              </>
            }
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
        {sensors.length > 1 && sensors.length <= 4 && (
          <Tabs value={String(cur.id)} onChange={(v) => { setSel(v); setSeries(0); }} items={sensors.map((s) => ({ value: String(s.id), label: s.name || `#${s.id}` }))} />
        )}
        {sensors.length > 4 && (
          <Select value={String(cur.id)} onChange={(e) => { setSel(e.target.value); setSeries(0); }} className="w-full sm:w-64" aria-label={t("sens.pick")}>
            {sensors.map((s) => (
              <option key={s.id} value={s.id}>
                {s.name || `#${s.id}`}
              </option>
            ))}
          </Select>
        )}
      </div>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{name}</CardTitle>
        </CardHeader>
        <CardContent className={cn("grid gap-2 transition-opacity", q.loading && "opacity-60")}>
          {others.length > 0 && (
            <Field label={t("sens.series")} hint={t("sens.series_hint")}>
              <Select value={series} onChange={(e) => setSeries(Number(e.target.value))} className="sm:w-80">
                <option value={0}>{`${tr("sens.type", cur.type)} (${cur.unit})`}</option>
                {others.map((s) => (
                  <option key={s.id} value={s.id}>
                    {`${tr("sens.type", s.type)} (${s.unit}), ${t("sens.until", { d: dayText(new Date(s.to * 1000), lang) })}`}
                  </option>
                ))}
              </Select>
            </Field>
          )}
          <LoadError q={q} />
          {!h && !q.error && <Loading q={q} />}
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
                {h.limited.length > 0 && ` ${t("sens.limited_note")}`}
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
                    <TD className="font-medium">
                      {z.zone_id ? z.name : t("sens.closed")} {assigned.has(z.zone_id) && <Badge variant="muted">{t("sens.assigned_badge")}</Badge>}
                    </TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{show(z.avg)}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{show(z.min)}</TD>
                    <TD className="text-right whitespace-nowrap tabular-nums">{show(z.max)}</TD>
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
