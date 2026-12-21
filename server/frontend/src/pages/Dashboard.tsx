import { AlertTriangle, BellOff, CalendarClock, ChevronRight, Clock, Cpu, Droplets, Gauge, Octagon, ShieldAlert, Sprout } from "lucide-react";
import { useMemo, useState } from "react";
import { stopControllers } from "@/lib/commands";
import { duration, time } from "@/lib/format";
import { useApi, useTick } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { Link } from "@/lib/router";
import { reading } from "@/lib/sensors";
import { store, useStore } from "@/lib/store";
import { remainingNow, type Device, type ServerAlarm } from "@/lib/types";
import { cn } from "@/lib/utils";
import { LinkBadge, ModeBadge, SimBadge } from "@/components/Badges";
import { LoadError } from "@/components/LoadError";
import { EmptyState, PageHeader, Progress, StatCard, StatusDot } from "@/components/Kit";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Dialog } from "@/components/ui/dialog";
import { WeatherCard } from "@/pages/weather";

interface Planned { device_name: string; program: string; start_utc: number; duration_s: number; skipped_dst: boolean }

export function DashboardPage() {
  const { t, lang } = useT();
  useTick();
  const devices = useStore((s) => s.devices);
  const user = useStore((s) => s.user);
  const list = useMemo(() => [...devices.values()].filter((d) => d.adopted).sort((a, b) => a.name.localeCompare(b.name)), [devices]);
  const [confirm, setConfirm] = useState(false);
  const [notStopped, setNotStopped] = useState<string[]>([]);
  const midnight = new Date();
  midnight.setHours(0, 0, 0, 0);
  const day = Math.floor(midnight.getTime() / 1000); // local day, not UTC
  const cal = useApi<{ planned: Planned[] }>(`calendar?t_from=${day}&t_to=${day + 86400}`);
  const alarmTick = useStore((s) => s.alarmTick);
  const alarms = useApi<{ alarms: ServerAlarm[] }>("alarms", [alarmTick]);
  const canControl = user?.role !== "viewer";

  const online = list.filter((d) => d.link.status === "online" || d.link.status === "degraded").length;
  const watering = list.filter((d) => d.state?.phase === "watering");
  const activeAlarms = alarms.data?.alarms.length ?? 0;
  const nowS = Date.now() / 1000;
  const next = (cal.data?.planned ?? []).filter((p) => !p.skipped_dst && p.start_utc >= nowS).sort((a, b) => a.start_utc - b.start_utc)[0];

  const stopAll = async () => {
    setConfirm(false);
    setNotStopped([]);
    const failed = await stopControllers(lang, list);
    setNotStopped(failed); // stays on screen, unlike a toast: somebody has to look at these controllers
    if (!failed.length) store.toast("ok", t("dash.stop_all_done", { n: list.length }));
  };

  return (
    <div className="grid gap-6">
      <PageHeader
        title={t("dash.title")}
        description={t("dash.autonomy")}
        actions={
          canControl &&
          list.length > 0 && (
            <Button variant="destructive" size="lg" onClick={() => setConfirm(true)}>
              <Octagon /> {t("dash.stop_all")}
            </Button>
          )
        }
      />

      {notStopped.length > 0 && (
        <Alert kind="error">
          <div className="font-semibold">{t("dash.stop_all_failed")}</div>
          {notStopped.map((x) => (
            <div key={x}>{x}</div>
          ))}
        </Alert>
      )}

      <LoadError q={alarms} />
      <LoadError q={cal} />

      <div className="grid grid-cols-2 gap-3 lg:grid-cols-4">
        <StatCard icon={Cpu} tone={online === list.length ? "success" : "warning"} label={t("dash.kpi.online")} value={`${online} / ${list.length}`} />
        <StatCard
          icon={Droplets}
          tone={watering.length ? "water" : "muted"}
          label={t("dash.kpi.watering")}
          value={watering.length}
          sub={watering.map((d) => d.zones.find((z) => z.id === d.state?.zone_id)?.name).filter(Boolean).join(", ") || undefined}
        />
        <StatCard icon={ShieldAlert} tone={activeAlarms ? "destructive" : "muted"} label={t("dash.kpi.alarms")} value={alarms.data ? activeAlarms : "—"} />
        <StatCard
          icon={CalendarClock}
          tone="primary"
          label={t("dash.kpi.next")}
          value={next ? time(next.start_utc, lang) : "—"}
          sub={next ? `${next.program} · ${next.device_name}` : t("dash.kpi.next_none")}
        />
      </div>

      {list.length === 0 ? (
        <Card>
          <EmptyState
            icon={Sprout}
            title={t("dash.no_devices")}
            action={
              <Link to="/devices" className="text-sm font-semibold text-primary hover:underline">
                {t("nav.devices")} →
              </Link>
            }
          />
        </Card>
      ) : (
        <div className="grid gap-4 sm:grid-cols-2 xl:grid-cols-3">
          {list.map((d) => (
            <DeviceCard key={d.device_id} d={d} />
          ))}
        </div>
      )}

      <div className="grid gap-4 lg:grid-cols-3">
        <Card>
          <CardHeader className="flex-row items-center justify-between">
            <CardTitle className="text-base">{t("dash.alarms")}</CardTitle>
            <Link to="/alarms" className="text-xs font-semibold text-primary hover:underline">
              {t("nav.alarms")} →
            </Link>
          </CardHeader>
          <CardContent className="grid gap-2 text-sm">
            {(alarms.data?.alarms ?? []).slice(0, 6).map((a) => (
              <div key={a.id} className="flex items-center gap-2.5 rounded-lg border px-3 py-2">
                <StatusDot tone={a.severity === "critical" ? "destructive" : "warning"} />
                <span className={cn("flex-1 truncate font-medium", a.severity === "critical" && "text-destructive")}>{a.code}</span>
                <span className="truncate text-xs text-muted-foreground">{devices.get(a.device_id)?.name ?? a.device_id}</span>
              </div>
            ))}
            {alarms.data && alarms.data.alarms.length === 0 && <EmptyState icon={BellOff} title={t("al.none")} className="py-3" />}
          </CardContent>
        </Card>
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dash.today")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-2 text-sm">
            {(cal.data?.planned ?? []).map((p, i) => (
              <div key={i} className={cn("flex items-center gap-3 rounded-lg border px-3 py-2", p.start_utc < nowS && "opacity-60")}>
                <span className="w-12 font-bold tabular-nums">{time(p.start_utc, lang)}</span>
                <span className="min-w-0 flex-1">
                  <span className="block truncate font-medium">{p.program}</span>
                  <span className="block truncate text-xs text-muted-foreground">
                    {p.device_name} · {duration(p.duration_s)}
                    {p.skipped_dst && ` · ${t("cal.dst_skip")}`}
                  </span>
                </span>
              </div>
            ))}
            {cal.data && cal.data.planned.length === 0 && <EmptyState icon={Clock} title={t("common.none")} className="py-3" />}
          </CardContent>
        </Card>
        <WeatherCard compact />
      </div>

      <Dialog open={confirm} onClose={() => setConfirm(false)} title={t("dash.stop_all")}>
        <p className="mb-5 text-sm">{t("dash.stop_all_confirm")}</p>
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
  const watering = s?.phase === "watering" && !!zone;
  // Progress only when the planned duration is known (a run started through this server); never guessed.
  const total = d.expected && d.expected.zone_id === s?.zone_id ? d.expected.until - d.expected.since : null;
  const shown = d.zones.slice(0, 8);
  return (
    <Link to={`/devices/${d.device_id}`} className="group block rounded-2xl focus-visible:outline-2" aria-label={`${d.name} · ${t("dash.open")}`}>
      <Card className={cn("flex h-full flex-col transition-[border-color,box-shadow] duration-200 group-hover:border-primary/40 group-hover:shadow-md", watering && "border-water/40")}>
        <CardHeader className="gap-2">
          <div className="flex items-start justify-between gap-2">
            <CardTitle className="truncate text-lg">{d.name}</CardTitle>
            <LinkBadge d={d} />
          </div>
          <div className="flex flex-wrap gap-1.5">
            <ModeBadge mode={s?.mode} />
            <SimBadge d={d} />
            {s?.alarm && (
              <Badge variant="destructive">
                {t("nav.alarms")}: {s.alarms}
              </Badge>
            )}
          </div>
        </CardHeader>
        <CardContent className="flex flex-1 flex-col gap-3">
          {watering ? (
            <div className="rounded-xl border border-water/25 bg-water/8 p-3">
              <div className="flex items-center gap-2 text-xs font-semibold text-water">
                <StatusDot tone="water" live />
                {t("dev.watering_now")}
              </div>
              <div className="mt-1 flex items-end justify-between gap-2">
                <span className="truncate text-base font-semibold">{zone.name || `#${zone.id}`}</span>
                <span className="text-2xl font-bold tabular-nums text-water">{duration(rem)}</span>
              </div>
              {total && rem !== null && <div className="mt-2"><Progress value={1 - rem / total} label={t("dash.remaining", { t: duration(rem) })} /></div>}
            </div>
          ) : (
            <div className="flex items-center gap-2 rounded-xl bg-muted/60 px-3 py-2.5 text-sm">
              <StatusDot tone={s?.mode === "fault" ? "destructive" : "muted"} />
              <span className="font-medium">{tr("phase", s?.phase)}</span>
              {s?.next_run && (
                <span className="ml-auto truncate text-xs text-muted-foreground">
                  <Clock className="mr-1 inline size-3.5 align-[-2px]" />
                  {new Date(s.next_run).toLocaleString(lang === "pl" ? "pl-PL" : "en-GB", { weekday: "short", hour: "2-digit", minute: "2-digit" })}
                </span>
              )}
            </div>
          )}
          {(d.sensors ?? []).map((m) => (
            <div key={m.id} className="flex items-center gap-2 px-1 text-sm">
              <Gauge className="size-4 shrink-0 text-muted-foreground" aria-hidden />
              <span className="min-w-0 flex-1 truncate text-muted-foreground">{m.name || `#${m.id}`}</span>
              {m.alarm && <Badge variant="warning">{t(`sens.alarm.${m.alarm}`)}</Badge>}
              <span className={cn("text-right", m.value !== null ? "font-semibold tabular-nums" : "text-xs font-medium text-muted-foreground")}>
                {m.value !== null ? reading(m, lang) : tr("sens.state", m.state)}
              </span>
            </div>
          ))}
          {unknown.length > 0 && (
            <div className="rounded-lg bg-destructive/10 px-3 py-2 text-sm font-semibold text-destructive">
              {t("output.unknown")}: {unknown.map((z) => z.name).join(", ")}
            </div>
          )}
          {d.divergence && (
            <div className="flex items-center gap-1.5 text-xs font-medium text-warning">
              <AlertTriangle className="size-3.5" aria-hidden /> {t("dev.divergence", { zone: String(d.expected?.zone_id ?? "") })}
            </div>
          )}
          {shown.length > 0 && (
            <div className="flex flex-wrap gap-1.5">
              {shown.map((z) => (
                <span
                  key={z.id}
                  className={cn(
                    "inline-flex max-w-full items-center gap-1.5 rounded-full border px-2 py-0.5 text-xs",
                    z.output_state === "on" ? "border-water/30 bg-water/10 font-semibold text-water" : "text-muted-foreground",
                  )}
                  title={`${z.name || `#${z.id}`} · ${tr("output", z.output_state)}`}
                >
                  <StatusDot tone={z.output_state === "on" ? "water" : z.output_state === "unknown" ? "destructive" : "muted"} className="size-2 [&>span]:size-2" />
                  <span className="truncate">{z.name || `#${z.id}`}</span>
                </span>
              ))}
              {d.zones.length > shown.length && <span className="px-1 text-xs text-muted-foreground">+{d.zones.length - shown.length}</span>}
            </div>
          )}
          <div className="mt-auto flex items-center justify-end gap-1 pt-1 text-xs font-semibold text-muted-foreground transition-colors group-hover:text-primary">
            {t("dash.open")}
            <ChevronRight className="size-4 transition-transform duration-200 group-hover:translate-x-0.5" />
          </div>
        </CardContent>
      </Card>
    </Link>
  );
}
