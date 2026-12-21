import { Coins, Droplets, Repeat, Timer } from "lucide-react";
import { useMemo, useState } from "react";
import { minutes, money, number } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT, type Lang } from "@/lib/i18n";
import { Chart } from "@/components/Chart";
import { EmptyState, StatCard } from "@/components/Kit";
import { LoadError } from "@/components/LoadError";
import { Alert } from "@/components/ui/alert";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

interface Agg { runs: number; seconds: number; liters: number | null; cost: number | null }
interface Stats {
  currency: string; price_per_m3: number | null; missing_flow: string[];
  series: (Agg & { bucket: string })[];
  zones: (Agg & { device_id: string; zone_id: number; name: string; flow_lpm: number | null; stopped_early: number })[];
  totals: Agg & { liters_complete: boolean };
}
type Range = "7" | "30" | "365";

const pad = (n: number) => String(n).padStart(2, "0");

/** Every bucket of the range (days or months, local time), so idle days show as zero instead of vanishing. */
function buckets(range: Range): string[] {
  const out: string[] = [];
  const now = new Date();
  if (range === "365") {
    for (let i = 11; i >= 0; i--) {
      const d = new Date(now.getFullYear(), now.getMonth() - i, 1);
      out.push(`${d.getFullYear()}-${pad(d.getMonth() + 1)}`);
    }
  } else {
    for (let i = Number(range) - 1; i >= 0; i--) {
      const d = new Date(now.getFullYear(), now.getMonth(), now.getDate() - i);
      out.push(`${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`);
    }
  }
  return out;
}

function bucketLabel(b: string, lang: Lang): string {
  const [y, m, d] = b.split("-").map(Number);
  const loc = lang === "pl" ? "pl-PL" : "en-GB";
  return d
    ? new Intl.DateTimeFormat(loc, { day: "numeric", month: "short" }).format(new Date(y, m - 1, d))
    : new Intl.DateTimeFormat(loc, { month: "short", year: "2-digit" }).format(new Date(y, m - 1, 1));
}

/** One measure per chart (never two value axes): thin bars, 4px rounded tops, value + unit in the tooltip. */
function barOption(labels: string[], values: number[], name: string, unit: string, lang: Lang) {
  return {
    xAxis: { type: "category" as const, data: labels },
    yAxis: { type: "value" as const, minInterval: 1, axisLabel: { formatter: (v: number) => number(v, lang, 0) } },
    series: [{ name, type: "bar" as const, data: values, barMaxWidth: 26, itemStyle: { borderRadius: [4, 4, 0, 0] } }],
    tooltip: { valueFormatter: (v: unknown) => `${number(Number(v), lang, 1)} ${unit}` },
  };
}

export function StatsPage() {
  const { t, lang } = useT();
  const [range, setRange] = useState<Range>("30");
  const now = Math.floor(Date.now() / 1000);
  const days = Number(range);
  const group = range === "365" ? "month" : "day";
  const s = useApi<Stats>(`stats?t_from=${now - days * 86400}&t_to=${now + 60}&group=${group}`, [range], range);
  const d = s.data;
  const { minutesOpt, litersOpt, hasLiters } = useMemo(() => {
    const byKey = new Map((d?.series ?? []).map((x) => [x.bucket, x]));
    const keys = [...new Set([...buckets(range), ...byKey.keys()])].sort();
    const labels = keys.map((k) => bucketLabel(k, lang));
    const mins = keys.map((k) => Math.round((byKey.get(k)?.seconds ?? 0) / 6) / 10);
    const liters = keys.map((k) => {
      const v = byKey.get(k)?.liters;
      return v === null || v === undefined ? 0 : Math.round(v);
    });
    const minutesOpt = barOption(labels, mins, t("stats.minutes"), t("unit.min"), lang);
    const litersOpt = barOption(labels, liters, t("stats.liters"), "l", lang);
    return { minutesOpt, litersOpt, hasLiters: liters.some((v) => v > 0) };
  }, [d, range, lang, t]);

  return (
    <div className="grid gap-5">
      <div className="flex flex-wrap items-center gap-3">
        <h1 className="flex-1 text-2xl font-bold md:text-[1.75rem]">{t("stats.title")}</h1>
        <Tabs<Range>
          value={range}
          onChange={setRange}
          items={[
            { value: "7", label: t("stats.days7") },
            { value: "30", label: t("stats.days30") },
            { value: "365", label: t("stats.days365") },
          ]}
        />
      </div>
      <LoadError q={s} />
      {d && (
        <div className="grid grid-cols-2 gap-3 lg:grid-cols-4">
          <StatCard icon={Repeat} label={t("stats.runs")} value={String(d.totals.runs)} />
          <StatCard icon={Timer} label={t("stats.minutes")} value={minutes(d.totals.seconds, lang)} />
          <StatCard
            icon={Droplets}
            tone="water"
            label={t("stats.liters")}
            value={d.totals.liters_complete || d.totals.liters ? number(d.totals.liters, lang, 0) + (d.totals.liters_complete ? "" : " *") : "—"}
          />
          <StatCard
            icon={Coins}
            tone="warning"
            label={`${t("stats.cost")} [${d.currency}]`}
            value={d.price_per_m3 === null ? "—" : money(d.totals.cost, lang) + (d.totals.liters_complete ? "" : " *")}
          />
        </div>
      )}
      {d && d.missing_flow.length > 0 && <Alert kind="warn">* {t("stats.missing_flow", { z: d.missing_flow.join(", ") })}</Alert>}
      {d && d.price_per_m3 === null && <Alert>{t("stats.no_price")}</Alert>}
      <div className="grid gap-4 xl:grid-cols-2">
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("stats.minutes")}</CardTitle>
          </CardHeader>
          <CardContent>
            {d && d.series.length === 0 ? (
              <EmptyState icon={Timer} title={t("stats.empty")} />
            ) : (
              <Chart option={minutesOpt} label={`${t("stats.minutes")} · ${t("stats.table_note")}`} />
            )}
          </CardContent>
        </Card>
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("stats.liters")}</CardTitle>
          </CardHeader>
          <CardContent>
            {hasLiters ? (
              <Chart option={litersOpt} series={2} label={`${t("stats.liters")} · ${t("stats.table_note")}`} />
            ) : (
              <EmptyState icon={Droplets} title={t("stats.liters_none")} />
            )}
          </CardContent>
        </Card>
      </div>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("dev.zones")}</CardTitle>
        </CardHeader>
        <CardContent>
          <Table>
            <THead>
              <TR>
                <TH>{t("common.zone")}</TH>
                <TH className="text-right">{t("stats.runs")}</TH>
                <TH className="text-right">{t("stats.stopped_early")}</TH>
                <TH className="text-right">{t("stats.minutes")}</TH>
                <TH className="text-right">{t("stats.liters")}</TH>
                <TH className="text-right">{t("stats.cost")}</TH>
              </TR>
            </THead>
            <TBody>
              {(d?.zones ?? []).map((z) => (
                <TR key={`${z.device_id}-${z.zone_id}`}>
                  <TD>
                    <span className="font-medium">{z.name}</span> <span className="text-xs text-muted-foreground">{z.device_id}</span>
                  </TD>
                  <TD className="text-right">{z.runs}</TD>
                  <TD className="text-right">{z.stopped_early}</TD>
                  <TD className="text-right">{minutes(z.seconds, lang)}</TD>
                  <TD className="text-right">{number(z.liters, lang, 0)}</TD>
                  <TD className="text-right">{money(z.cost, lang)}</TD>
                </TR>
              ))}
            </TBody>
          </Table>
        </CardContent>
      </Card>
    </div>
  );
}
