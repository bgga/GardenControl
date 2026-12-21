import { CloudRain, CloudSun, Thermometer } from "lucide-react";
import { useState } from "react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { useApi } from "@/lib/hooks";
import { useT, type Key } from "@/lib/i18n";
import { store, useStore } from "@/lib/store";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";

interface Weather {
  enabled: boolean;
  fetched_at?: number;
  daily?: { time?: string[]; precipitation_sum?: number[]; et0_fao_evapotranspiration?: number[]; temperature_2m_max?: number[]; temperature_2m_min?: number[] };
  suggestion?: { adjust_pct: number | null; reason: string; et0_mm?: number; rain_mm?: number; tmin_c?: number };
}

export function WeatherCard({ compact }: { compact?: boolean }) {
  const { t, lang } = useT();
  const w = useApi<Weather>("weather");
  const user = useStore((s) => s.user);
  const devices = useStore((s) => s.devices);
  const [busy, setBusy] = useState(false);
  const sug = w.data?.suggestion;
  const reason = sug ? t(`weather.reason.${sug.reason}` as Key, { et0: String(sug.et0_mm ?? ""), rain: String(sug.rain_mm ?? ""), t: String(sug.tmin_c ?? "") }) : "";
  const makeDrafts = async () => {
    if (sug?.adjust_pct === null || sug?.adjust_pct === undefined) return;
    setBusy(true);
    try {
      const ids = [...devices.values()].filter((d) => d.adopted && d.rest_configured).map((d) => d.device_id);
      const r = await api.post<{ results: Record<string, string> }>("weather/drafts", { device_ids: ids, adjust_pct: sug.adjust_pct });
      const skipped = ids.filter((id) => r.results[id] === "draft_conflict").map((id) => devices.get(id)?.name ?? id);
      if (skipped.length < ids.length) store.toast("ok", t("weather.drafts_done"));
      if (skipped.length) store.toast("warn", t("weather.drafts_skipped", { list: skipped.join(", ") }));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    } finally {
      setBusy(false);
    }
  };
  return (
    <Card>
      <CardHeader>
        <CardTitle className="flex items-center gap-2 text-base">
          <CloudSun className="size-4" /> {t("dash.weather")}
        </CardTitle>
      </CardHeader>
      <CardContent className="grid gap-2 text-sm">
        {!w.data?.enabled ? (
          <span className="text-muted-foreground">{t("weather.disabled")}</span>
        ) : (
          <>
            {sug && sug.adjust_pct !== null && <div className="font-medium">{t("weather.suggestion", { p: sug.adjust_pct })}</div>}
            <div className="text-muted-foreground">{reason}</div>
            {!compact && w.data.daily?.time && (
              <div className="grid grid-cols-3 gap-2 text-xs">
                {w.data.daily.time.map((d, i) => (
                  <div key={d} className="grid gap-0.5 rounded-lg bg-muted p-2.5 tabular-nums">
                    <div className="font-semibold">{new Date(`${d}T12:00:00`).toLocaleDateString(lang === "pl" ? "pl-PL" : "en-GB", { weekday: "short", day: "numeric", month: "short" })}</div>
                    <div className="flex items-center gap-1 text-water"><CloudRain className="size-3.5" aria-hidden /> {w.data!.daily!.precipitation_sum?.[i]} mm</div>
                    <div className="text-muted-foreground">ET0 {w.data!.daily!.et0_fao_evapotranspiration?.[i]} mm</div>
                    <div className="flex items-center gap-1"><Thermometer className="size-3.5 text-muted-foreground" aria-hidden /> {w.data!.daily!.temperature_2m_min?.[i]}…{w.data!.daily!.temperature_2m_max?.[i]} °C</div>
                  </div>
                ))}
              </div>
            )}
            {user?.role === "admin" && sug?.adjust_pct !== null && sug?.adjust_pct !== undefined && (
              <Button size="sm" variant="outline" onClick={makeDrafts} disabled={busy}>
                {t("weather.make_drafts")}
              </Button>
            )}
            <span className="text-xs text-muted-foreground">Open-Meteo.com (CC BY 4.0)</span>
          </>
        )}
      </CardContent>
    </Card>
  );
}
