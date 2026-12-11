import { useMemo, useState } from "react";
import { minutes, number } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { Chart } from "@/components/Chart";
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

export function StatsPage() {
  const { t, lang } = useT();
  const [range, setRange] = useState<Range>("30");
  const now = Math.floor(Date.now() / 1000);
  const days = Number(range);
  const group = range === "365" ? "month" : "day";
  const s = useApi<Stats>(`stats?t_from=${now - days * 86400}&t_to=${now + 60}&group=${group}`, [range]);
  const option = useMemo(() => {
    const ser = s.data?.series ?? [];
    return {
      xAxis: { type: "category" as const, data: ser.map((x) => x.bucket) },
      yAxis: [{ type: "value" as const, name: "min" }, { type: "value" as const, name: "l", splitLine: { show: false } }],
      series: [
        { name: t("stats.minutes"), type: "bar" as const, data: ser.map((x) => Math.round(x.seconds / 6) / 10) },
        { name: t("stats.liters"), type: "line" as const, yAxisIndex: 1, smooth: true, data: ser.map((x) => (x.liters ? Math.round(x.liters) : 0)) },
      ],
    };
  }, [s.data, t]);
  const d = s.data;
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-2">
        <h1 className="flex-1 text-2xl font-semibold">{t("stats.title")}</h1>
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
      {d && (
        <div className="grid grid-cols-2 gap-3 md:grid-cols-4">
          <Kpi label={t("stats.runs")} value={String(d.totals.runs)} />
          <Kpi label={t("stats.minutes")} value={minutes(d.totals.seconds, lang)} />
          <Kpi label={t("stats.liters")} value={d.totals.liters_complete || d.totals.liters ? number(d.totals.liters, lang, 0) + (d.totals.liters_complete ? "" : " *") : "—"} />
          <Kpi label={`${t("stats.cost")} [${d.currency}]`} value={d.price_per_m3 === null ? "—" : number(d.totals.cost, lang, 2) + (d.totals.liters_complete ? "" : " *")} />
        </div>
      )}
      {d && d.missing_flow.length > 0 && <Alert kind="warn">* {t("stats.missing_flow", { z: d.missing_flow.join(", ") })}</Alert>}
      {d && d.price_per_m3 === null && <Alert>{t("stats.no_price")}</Alert>}
      <Card>
        <CardContent className="pt-4">
          {d && d.series.length === 0 ? <p className="text-sm text-muted-foreground">{t("stats.empty")}</p> : <Chart option={option} label={t("stats.title")} />}
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("dev.zones")}</CardTitle>
        </CardHeader>
        <CardContent>
          <Table>
            <THead>
              <TR>
                <TH>{t("common.zone")}</TH>
                <TH>{t("stats.runs")}</TH>
                <TH>{t("stats.stopped_early")}</TH>
                <TH>{t("stats.minutes")}</TH>
                <TH>{t("stats.liters")}</TH>
                <TH>{t("stats.cost")}</TH>
              </TR>
            </THead>
            <TBody>
              {(d?.zones ?? []).map((z) => (
                <TR key={`${z.device_id}-${z.zone_id}`}>
                  <TD>
                    {z.name} <span className="text-xs text-muted-foreground">{z.device_id}</span>
                  </TD>
                  <TD>{z.runs}</TD>
                  <TD>{z.stopped_early}</TD>
                  <TD>{minutes(z.seconds, lang)}</TD>
                  <TD>{number(z.liters, lang, 0)}</TD>
                  <TD>{number(z.cost, lang, 2)}</TD>
                </TR>
              ))}
            </TBody>
          </Table>
        </CardContent>
      </Card>
    </div>
  );
}

function Kpi({ label, value }: { label: string; value: string }) {
  return (
    <Card>
      <CardContent className="pt-4">
        <div className="text-xs text-muted-foreground">{label}</div>
        <div className="text-2xl font-semibold tabular-nums">{value}</div>
      </CardContent>
    </Card>
  );
}
