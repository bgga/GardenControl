import { Octagon, Timer } from "lucide-react";
import { useMemo, useState } from "react";
import { sendCommand } from "@/lib/commands";
import { duration, time } from "@/lib/format";
import { useApi, useTick } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { Link } from "@/lib/router";
import { useStore } from "@/lib/store";
import { remainingNow, type Device, type ServerAlarm } from "@/lib/types";
import { LinkBadge, ModeBadge, SimBadge } from "@/components/Badges";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Dialog } from "@/components/ui/dialog";
import { WeatherCard } from "@/pages/weather";

export function DashboardPage() {
  const { t, lang } = useT();
  useTick();
  const devices = useStore((s) => s.devices);
  const user = useStore((s) => s.user);
  const list = useMemo(() => [...devices.values()].filter((d) => d.adopted).sort((a, b) => a.name.localeCompare(b.name)), [devices]);
  const [confirm, setConfirm] = useState(false);
  const midnight = new Date();
  midnight.setHours(0, 0, 0, 0);
  const day = Math.floor(midnight.getTime() / 1000); // local day, not UTC
  const cal = useApi<{ planned: { device_name: string; program: string; start_utc: number; duration_s: number; skipped_dst: boolean }[] }>(
    `calendar?t_from=${day}&t_to=${day + 86400}`,
  );
  const eventTick = useStore((s) => s.eventTick);
  const alarms = useApi<{ alarms: ServerAlarm[] }>("alarms", [eventTick]);
  const canControl = user?.role !== "viewer";

  const stopAll = async () => {
    setConfirm(false);
    await Promise.all(list.filter((d) => d.link.status !== "offline").map((d) => sendCommand(lang, d.device_id, "stop")));
  };

  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-3">
        <h1 className="flex-1 text-2xl font-semibold">{t("dash.title")}</h1>
        {canControl && list.length > 0 && (
          <Button variant="destructive" size="lg" onClick={() => setConfirm(true)}>
            <Octagon /> {t("dash.stop_all")}
          </Button>
        )}
      </div>
      <p className="text-xs text-muted-foreground">{t("dash.autonomy")}</p>
      {list.length === 0 && <Alert>{t("dash.no_devices")}</Alert>}
      <div className="grid gap-3 sm:grid-cols-2 xl:grid-cols-3">
        {list.map((d) => (
          <DeviceCard key={d.device_id} d={d} />
        ))}
      </div>
      <div className="grid gap-3 lg:grid-cols-3">
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dash.alarms")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-1 text-sm">
            {(alarms.data?.alarms ?? []).slice(0, 6).map((a) => (
              <div key={a.id} className="flex justify-between gap-2">
                <span className={a.severity === "critical" ? "font-medium text-destructive" : ""}>{a.code}</span>
                <span className="text-muted-foreground">{devices.get(a.device_id)?.name ?? a.device_id}</span>
              </div>
            ))}
            {alarms.data && alarms.data.alarms.length === 0 && <span className="text-muted-foreground">{t("al.none")}</span>}
            <Link to="/alarms" className="mt-1 text-xs text-primary">
              {t("nav.alarms")} →
            </Link>
          </CardContent>
        </Card>
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dash.today")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-1 text-sm">
            {(cal.data?.planned ?? []).map((p, i) => (
              <div key={i} className="flex justify-between gap-2">
                <span>
                  {time(p.start_utc, lang)} · {p.program}
                  {p.skipped_dst && <span className="text-muted-foreground"> ({t("cal.dst_skip")})</span>}
                </span>
                <span className="text-muted-foreground">
                  {p.device_name} · {duration(p.duration_s)}
                </span>
              </div>
            ))}
            {cal.data && cal.data.planned.length === 0 && <span className="text-muted-foreground">{t("common.none")}</span>}
          </CardContent>
        </Card>
        <WeatherCard compact />
      </div>
      <Dialog open={confirm} onClose={() => setConfirm(false)} title={t("dash.stop_all")}>
        <p className="mb-4 text-sm">{t("dash.stop_all_confirm")}</p>
        <div className="flex justify-end gap-2">
          <Button variant="outline" onClick={() => setConfirm(false)}>
            {t("common.cancel")}
          </Button>
          <Button variant="destructive" onClick={stopAll}>
            <Octagon /> {t("dash.stop_all")}
          </Button>
        </div>
      </Dialog>
    </div>
  );
}

function DeviceCard({ d }: { d: Device }) {
  const { t, tr, lang } = useT();
  const s = d.state;
  const rem = remainingNow(d);
  const zone = d.zones.find((z) => z.id === s?.zone_id);
  const unknown = d.zones.filter((z) => z.output_state === "unknown");
  return (
    <Link to={`/devices/${d.device_id}`} className="block rounded-xl focus-visible:outline-2">
      <Card className="h-full transition-colors hover:border-primary/50">
        <CardHeader>
          <div className="flex items-start justify-between gap-2">
            <CardTitle className="truncate">{d.name}</CardTitle>
            <LinkBadge d={d} />
          </div>
          <div className="flex flex-wrap gap-1.5">
            <ModeBadge mode={s?.mode} />
            <SimBadge d={d} />
            {s?.alarm && <span className="rounded-md bg-destructive px-2 py-0.5 text-xs text-destructive-foreground">{t("nav.alarms")}: {s.alarms}</span>}
          </div>
        </CardHeader>
        <CardContent className="grid gap-1 text-sm">
          {s?.phase === "watering" && zone ? (
            <div className="flex items-center gap-2 font-medium text-primary">
              <Timer className="size-4" />
              {t("dash.watering", { zone: zone.name || `#${zone.id}` })} · {t("dash.remaining", { t: duration(rem) })}
            </div>
          ) : (
            <div className="text-muted-foreground">{tr("phase", s?.phase)}</div>
          )}
          {unknown.length > 0 && <div className="font-medium text-destructive">{t("output.unknown")}: {unknown.map((z) => z.name).join(", ")}</div>}
          {s?.next_run && <div className="text-xs text-muted-foreground">{t("dash.next_run", { t: new Date(s.next_run).toLocaleString(lang === "pl" ? "pl-PL" : "en-GB") })}</div>}
          {d.divergence && <div className="text-xs text-warning">⚠ {t("dev.divergence", { zone: String(d.expected?.zone_id ?? "") })}</div>}
        </CardContent>
      </Card>
    </Link>
  );
}
