import { AlertTriangle, CalendarClock, ChevronRight, Droplets, History, X } from "lucide-react";
import { dayTime, duration, durationText, number } from "@/lib/format";
import { useT } from "@/lib/i18n";
import { Link } from "@/lib/router";
import type { Device } from "@/lib/types";
import { Progress } from "@/components/Kit";
import { Badge, type BadgeVariant } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { cn } from "@/lib/utils";
import type { ColorBy } from "./Plan";
import { ageStep, daysSince, DEFAULT_COLOR, liveState, zoneKey, type LiveState, type MapZone } from "./zones";

const stateVariant: Record<LiveState, BadgeVariant> = { watering: "water", offline: "warning", unknown: "destructive", disabled: "muted", idle: "muted" };

const Fact = ({ icon: Icon, label, children }: { icon: typeof Droplets; label: string; children: React.ReactNode }) => (
  <div className="flex items-start gap-3">
    <Icon className="mt-0.5 size-4 shrink-0 text-muted-foreground" aria-hidden />
    <div className="min-w-0 text-sm">
      <div className="text-xs text-muted-foreground">{label}</div>
      {children}
    </div>
  </div>
);

/** Water for a time, from the zone's flow and area set on the server; empty without a flow. */
function useWater() {
  const { lang } = useT();
  return (z: MapZone, seconds: number): string => {
    if (!z.flow_lpm) return "";
    const liters = (seconds / 60) * z.flow_lpm;
    return ` · ${number(liters, lang, 0)} l${z.area_m2 ? ` (${number(liters / z.area_m2, lang, 1)} l/m²)` : ""}`;
  };
}

export function ZoneDetails({ z, d, onClose }: { z: MapZone; d?: Device; onClose: () => void }) {
  const { t, tr, lang } = useT();
  const water = useWater();
  const { state, remaining } = liveState(z, d);
  const total = d?.expected && d.expected.zone_id === z.zone_id ? d.expected.until - d.expected.since : null;
  const mode = d?.state?.mode;
  return (
    <Card className={cn(state === "watering" && "border-water/50")} aria-live="polite">
      <CardHeader className="flex-row items-start gap-2">
        <div className="min-w-0 flex-1">
          <CardTitle className="text-lg">
            <span className="mr-2 text-sm font-medium text-muted-foreground">{z.zone_id}</span>
            {z.name || "—"}
          </CardTitle>
          <div className="mt-1.5 flex flex-wrap items-center gap-2">
            <Badge variant={stateVariant[state]}>{t(`map.state.${state}`)}</Badge>
          </div>
        </div>
        <Button variant="ghost" size="icon" className="-mt-2 -mr-2" onClick={onClose} aria-label={t("common.close")} title={t("common.close")}>
          <X />
        </Button>
      </CardHeader>
      <CardContent className="grid gap-4">
        {state === "watering" && (
          <div className="rounded-xl bg-water/10 p-3">
            <div className="text-xs font-semibold text-water">{t("map.left")}</div>
            <div className="text-3xl font-bold tabular-nums text-water">{duration(remaining)}</div>
            {!!total && remaining !== null && <div className="mt-2"><Progress value={1 - remaining / total} label={t("dash.remaining", { t: duration(remaining) })} /></div>}
          </div>
        )}
        <Fact icon={History} label={t("map.last")}>
          {z.history ? (
            <>
              <div className="font-semibold first-letter:uppercase">{dayTime(z.history.last_utc, lang)}</div>
              <div className="text-xs text-muted-foreground">
                {t("map.last_day", { t: durationText(z.history.last_day_s) })}
                {water(z, z.history.last_day_s)}
              </div>
            </>
          ) : (
            <div className="font-semibold">{t("map.never")}</div>
          )}
        </Fact>
        <Fact icon={CalendarClock} label={t("map.next")}>
          {z.next ? (
            <>
              <div className="font-semibold first-letter:uppercase">{z.next.utc ? dayTime(z.next.utc, lang) : t("map.next_unknown")}</div>
              <div className="text-xs text-muted-foreground">
                {z.next.program} · {durationText(z.next.seconds)}
                {water(z, z.next.seconds)}
              </div>
              {mode && mode !== "auto" && state !== "offline" && (
                <div className="mt-1 flex items-center gap-1.5 text-xs font-medium">
                  <AlertTriangle className="size-3.5 shrink-0 text-warning" aria-hidden /> {t("cfg.schedule_stopped", { mode: tr("mode", mode) })}
                </div>
              )}
            </>
          ) : (
            <div className="font-semibold">{t("map.not_scheduled")}</div>
          )}
        </Fact>
        <Fact icon={Droplets} label={t("map.week")}>
          <div className="font-semibold">{z.history?.week_s ? `${durationText(z.history.week_s)}${water(z, z.history.week_s)}` : t("map.week_none")}</div>
          {!z.flow_lpm && <div className="text-xs text-muted-foreground">{t("map.no_flow")}</div>}
        </Fact>
        <Link to={`/devices/${z.device_id}`} className="inline-flex w-fit items-center gap-1 text-sm font-semibold text-primary hover:underline">
          {t("map.open", { name: d?.name ?? z.device_id })} <ChevronRight className="size-4" aria-hidden />
        </Link>
      </CardContent>
    </Card>
  );
}

export function ZoneList({ zones, devices, hasPlan, colorBy, selected, hover, onHover, onSelect }: {
  zones: MapZone[]; devices: ReadonlyMap<string, Device>; hasPlan: boolean; colorBy: ColorBy; selected: string | null; hover: string | null;
  onHover: (key: string | null) => void; onSelect: (key: string) => void;
}) {
  const { t, lang } = useT();
  const ids = [...new Set(zones.map((z) => z.device_id))];
  return (
    <Card>
      <CardHeader>
        <CardTitle className="text-base">{t("dev.zones")}</CardTitle>
      </CardHeader>
      <CardContent className="px-2 pb-2">
        {zones.length === 0 && <p className="px-3 pb-3 text-sm text-muted-foreground">{t("common.none")}</p>}
        {ids.map((id) => (
          <div key={id}>
            {ids.length > 1 && <h4 className="px-3 pt-2 pb-1 text-xs font-semibold text-muted-foreground">{devices.get(id)?.name ?? id}</h4>}
            <ul>
              {zones.filter((z) => z.device_id === id).map((z) => {
                const key = zoneKey(z);
                const { state, remaining } = liveState(z, devices.get(id));
                const last = z.history ? `${t("map.last_short")} ${dayTime(z.history.last_utc, lang)}` : t("map.never");
                const age = colorBy === "age" && `color-mix(in oklch, var(--water) ${ageStep(daysSince(z.history?.last_utc)).opacity * 100}%, transparent)`;
                return (
                  <li key={key}>
                    <button
                      type="button"
                      aria-pressed={key === selected}
                      onClick={() => onSelect(key)}
                      onPointerEnter={(e) => e.pointerType === "mouse" && onHover(key)}
                      onPointerLeave={() => onHover(null)}
                      className={cn("flex min-h-12 w-full cursor-pointer items-center gap-3 rounded-lg px-3 py-1.5 text-left text-sm transition-colors", key === selected ? "bg-accent" : (key === hover && "bg-muted/60"))}
                    >
                      <span className="size-3.5 shrink-0 rounded border" style={{ backgroundColor: age || (z.color ?? DEFAULT_COLOR) }} aria-hidden />
                      <span className="min-w-0 flex-1">
                        <span className="flex items-baseline gap-1.5">
                          <span className="text-xs text-muted-foreground tabular-nums">{z.zone_id}</span>
                          <span className="truncate font-semibold">{z.name || "—"}</span>
                        </span>
                        <span className={cn("block truncate text-xs", state === "watering" ? "font-semibold text-water" : "text-muted-foreground")}>
                          {state === "watering" ? `${t("map.state.watering")} · ${t("map.left_short", { t: duration(remaining) })}` : state === "idle" ? last : t(`map.state.${state}`)}
                        </span>
                      </span>
                      {hasPlan && !z.map_points && <span className="text-xs text-muted-foreground">{t("map.no_area")}</span>}
                    </button>
                  </li>
                );
              })}
            </ul>
          </div>
        ))}
      </CardContent>
    </Card>
  );
}
