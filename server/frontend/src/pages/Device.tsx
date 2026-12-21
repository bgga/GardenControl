import { CalendarClock, CheckCheck, ChevronLeft, Octagon, Pencil, Play, RefreshCw, ShieldCheck, ShieldOff, Sprout, Square, Trash2 } from "lucide-react";
import { useState } from "react";
import { api } from "@/lib/api";
import { errorText, sendCommand } from "@/lib/commands";
import { duration, relative } from "@/lib/format";
import { useTick } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { Link, navigate } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import { remainingNow, type Device } from "@/lib/types";
import { LinkBadge, ModeBadge, OutputBadge, SimBadge } from "@/components/Badges";
import { EmptyState, PageHeader, Progress, StatusDot } from "@/components/Kit";
import { cn } from "@/lib/utils";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Dialog } from "@/components/ui/dialog";
import { Field, Input, Select, UnitInput } from "@/components/ui/input";
import { Tabs } from "@/components/ui/tabs";
import { CommandsTab } from "@/pages/device/CommandsTab";
import { useProgramNames } from "@/pages/device/config";
import { ConfigTab } from "@/pages/device/ConfigTab";
import { SensorsTab } from "@/pages/device/SensorsTab";
import { ZoneMetaTab } from "@/pages/device/ZoneMetaTab";

type Tab = "control" | "sensors" | "config" | "zones" | "commands";

export function DevicePage({ id }: { id: string }) {
  const { t, lang } = useT();
  const d = useStore((s) => s.devices.get(id));
  const loaded = useStore((s) => s.devicesLoaded);
  const user = useStore((s) => s.user);
  const [tab, setTab] = useState<Tab>("control");
  const [rename, setRename] = useState(false);
  const [forget, setForget] = useState(false);
  if (!d) return <Alert kind={loaded ? "warn" : "info"}>{t(loaded ? "dev.unknown" : "common.loading")}</Alert>;
  const isAdmin = user?.role === "admin";
  return (
    <div className="grid gap-5">
      <div className="grid gap-2">
        <Link to="/devices" className="inline-flex w-fit items-center gap-1 text-sm font-medium text-muted-foreground hover:text-primary">
          <ChevronLeft className="size-4" /> {t("nav.devices")}
        </Link>
        <PageHeader
          title={
            <>
              <span className="min-w-0">{d.name}</span>
              <span className="flex flex-wrap items-center gap-1.5 text-base font-normal">
                <LinkBadge d={d} />
                <ModeBadge mode={d.state?.mode} />
                <SimBadge d={d} />
              </span>
            </>
          }
          description={<span className="font-mono text-xs">{d.device_id}</span>}
          actions={
            <>
              {user?.role !== "viewer" && d.rest_configured && (
                <Button variant="outline" size="sm" onClick={() => api.post(`devices/${id}/sync`).then(() => store.toast("ok", t("dev.sync")), (e) => store.toast("error", errorText(lang, e)))}>
                  <RefreshCw /> {t("dev.sync")}
                </Button>
              )}
              {isAdmin && (
                <>
                  <Button variant="outline" size="sm" onClick={() => setRename(true)}>
                    <Pencil /> {t("dev.rename")}
                  </Button>
                  <Button variant="ghost" size="sm" className="text-destructive hover:bg-destructive/10 hover:text-destructive" onClick={() => setForget(true)} aria-label={t("dev.forget")} title={t("dev.forget")}>
                    <Trash2 />
                  </Button>
                </>
              )}
            </>
          }
        />
      </div>
      {!d.adopted && <Alert kind="warn">{t("dev.discovered")}</Alert>}
      {d.proto < 1 && <Alert kind="warn">{t("dev.proto0")}</Alert>}
      {d.link.status === "offline" && <Alert kind="error">{t("dev.offline_note")}</Alert>}
      {d.divergence && <Alert kind="warn">{t("dev.divergence", { zone: String(d.expected?.zone_id ?? "") })}</Alert>}
      <Tabs<Tab>
        value={tab}
        onChange={setTab}
        items={[
          { value: "control", label: t("dev.tab.control") },
          ...(d.sensors?.length ? [{ value: "sensors" as const, label: t("dev.tab.sensors") }] : []),
          { value: "config", label: t("dev.tab.config") },
          { value: "zones", label: t("dev.tab.zones") },
          { value: "commands", label: t("dev.tab.commands") },
        ]}
      />
      {tab === "control" && <Control d={d} canControl={user?.role !== "viewer" && d.adopted} />}
      {tab === "sensors" && <SensorsTab d={d} />}
      {tab === "config" && <ConfigTab d={d} isAdmin={isAdmin} />}
      {tab === "zones" && <ZoneMetaTab d={d} isAdmin={isAdmin} />}
      {tab === "commands" && <CommandsTab d={d} />}
      <Dialog open={rename} onClose={() => setRename(false)} title={t("dev.rename")}>
        <RenameForm d={d} onDone={() => setRename(false)} />
      </Dialog>
      <Dialog open={forget} onClose={() => setForget(false)} title={t("dev.forget")}>
        <p className="mb-5 text-sm">{t("dev.forget_confirm", { id })}</p>
        <div className="flex justify-end gap-2">
          <Button variant="outline" onClick={() => setForget(false)}>
            {t("common.cancel")}
          </Button>
          <Button
            variant="destructive"
            onClick={async () => {
              try {
                await api.del(`devices/${id}`);
                navigate("/devices");
              } catch (e) {
                store.toast("error", errorText(lang, e));
              }
            }}
          >
            <Trash2 /> {t("dev.forget")}
          </Button>
        </div>
      </Dialog>
    </div>
  );
}

function RenameForm({ d, onDone }: { d: Device; onDone: () => void }) {
  const { t, lang } = useT();
  const [name, setName] = useState(d.name);
  return (
    <form
      className="grid gap-3"
      onSubmit={async (e) => {
        e.preventDefault();
        try {
          store.upsertDevice(await api.patch<Device>(`devices/${d.device_id}`, { name }));
          onDone();
        } catch (err) {
          store.toast("error", errorText(lang, err));
        }
      }}
    >
      <Field label={t("common.name")}>
        <Input value={name} onChange={(e) => setName(e.target.value)} maxLength={48} required />
      </Field>
      <div className="flex justify-end">
        <Button type="submit">{t("common.save")}</Button>
      </div>
    </form>
  );
}

function minutesOf(s: number): string {
  return String(Math.round((s / 60) * 10) / 10);
}

function Control({ d, canControl }: { d: Device; canControl: boolean }) {
  const { t, tr, lang } = useT();
  useTick();
  const [armMode, setArmMode] = useState("manual");
  const [durations, setDurations] = useState<Record<number, string>>({});
  const s = d.state;
  const rem = remainingNow(d);
  const cmd = (command: string, extra: Record<string, unknown> = {}) => sendCommand(lang, d.device_id, command, extra);
  const progNames = useProgramNames(d.device_id, d.config.reported_revision);
  const zone = d.zones.find((z) => z.id === s?.zone_id);
  const watering = s?.phase === "watering";
  const total = d.expected && d.expected.zone_id === s?.zone_id ? d.expected.until - d.expected.since : null;
  return (
    <div className="grid items-start gap-4 lg:grid-cols-3">
      <div className="grid gap-4">
        <Card className={cn(watering && "border-water/40")}>
          <CardHeader>
            <CardTitle className="text-base">{t("common.status")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-4">
            {watering ? (
              <div className="rounded-xl border border-water/25 bg-water/8 p-4">
                <div className="flex items-center gap-2 text-xs font-semibold text-water">
                  <StatusDot tone="water" live /> {t("dev.watering_now")}
                </div>
                <div className="mt-1 truncate text-lg font-semibold">{zone?.name ?? `#${s?.zone_id}`}</div>
                <div className="text-4xl font-bold tabular-nums text-water">{duration(rem)}</div>
                {total && rem !== null && <div className="mt-3"><Progress value={1 - rem / total} label={t("dash.remaining", { t: duration(rem) })} /></div>}
              </div>
            ) : (
              <div className="flex items-center gap-3 rounded-xl bg-muted/60 p-4">
                <StatusDot tone={s?.mode === "fault" ? "destructive" : "muted"} className="size-3 [&>span]:size-3" />
                <div>
                  <div className="text-lg font-semibold">{tr("phase", s?.phase)}</div>
                  <div className="text-xs text-muted-foreground">{tr("mode", s?.mode)}</div>
                </div>
              </div>
            )}
            {d.hw_status === "UNVERIFIED_HARDWARE" && <Badge variant="warning" className="w-fit">{t("dev.hw_unverified")}</Badge>}
            {d.hw_status === "BENCH_TEST" && <Badge variant="destructive" className="w-fit">{t("dev.hw_bench")}</Badge>}
            {d.hw_status === "HIL_VALIDATED" && (
              <Badge variant="success" className="w-fit">{t("dev.hw_validated", { v: d.hil_report ?? "" })}</Badge>
            )}
            {s?.time_valid === false && <Alert kind="warn">time_valid=false</Alert>}
            {canControl && (
              <Button variant="destructive" size="lg" className="w-full" onClick={() => cmd("stop")}>
                <Octagon /> {t("dev.stop")}
              </Button>
            )}
          </CardContent>
        </Card>

        {canControl && (
          <Card>
            <CardHeader>
              <CardTitle className="text-base">{t("dev.mode_title")}</CardTitle>
            </CardHeader>
            <CardContent className="grid gap-2.5">
              <div className="flex gap-2">
                <Select value={armMode} onChange={(e) => setArmMode(e.target.value)} aria-label={t("dev.arm")} className="flex-1">
                  {["manual", "auto", "service"].map((m) => (
                    <option key={m} value={m}>
                      {tr("mode", m)}
                    </option>
                  ))}
                </Select>
                <Button onClick={() => cmd("arm", { mode: armMode })}>
                  <ShieldCheck /> {t("dev.arm")}
                </Button>
              </div>
              <div className="flex flex-wrap gap-2 [&>button]:flex-1">
                <Button variant="outline" onClick={() => cmd("disarm")}>
                  <ShieldOff /> {t("dev.disarm")}
                </Button>
                <Button variant="outline" onClick={() => cmd("ack_all")}>
                  <CheckCheck /> {t("dev.ack_all")}
                </Button>
              </div>
              <p className="text-xs text-muted-foreground">{t("al.ack_note")}</p>
            </CardContent>
          </Card>
        )}

        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dev.details")}</CardTitle>
          </CardHeader>
          <CardContent>
            <dl className="grid grid-cols-[auto_1fr] gap-x-4 gap-y-2 text-sm">
              <dt className="text-muted-foreground">{t("link.mqtt")}</dt>
              <dd className="flex items-center gap-2">
                <StatusDot tone={d.link.mqtt === "up" ? "success" : d.link.mqtt === "down" ? "destructive" : "muted"} /> {tr("chan", d.link.mqtt)}
              </dd>
              <dt className="text-muted-foreground">{t("link.rest")}</dt>
              <dd className="flex flex-wrap items-center gap-2">
                <StatusDot tone={d.link.rest === "up" ? "success" : d.link.rest === "down" ? "destructive" : "muted"} /> {tr("chan", d.link.rest)}
                {d.link.rest_error && <span className="text-xs text-muted-foreground">({d.link.rest_error})</span>}
              </dd>
              <dt className="text-muted-foreground">{t("dev.state_source")}</dt>
              <dd>{s?.source ?? "—"}</dd>
              <dt className="text-muted-foreground">{t("dev.fw")}</dt>
              <dd>
                {d.fw_version || "—"} · {t("dev.proto")} {d.proto}
              </dd>
              <dt className="text-muted-foreground">{t("dev.boot")}</dt>
              <dd className="truncate font-mono text-xs leading-5">{d.boot_id || "—"}</dd>
              <dt className="text-muted-foreground">{t("dev.last_seen")}</dt>
              <dd>{relative(d.last_seen, lang)}</dd>
            </dl>
          </CardContent>
        </Card>
      </div>

      <div className="grid gap-4 lg:col-span-2">
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dev.zones")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-2">
            {d.zones.map((z) => {
              const active = watering && s?.zone_id === z.id;
              const max = z.max_s ?? 7200;
              const dur = durations[z.id] ?? minutesOf(z.manual_duration_s || z.default_s || 60);
              const seconds = Math.min(max, Math.max(1, Math.round((parseFloat(dur.replace(",", ".")) || 0) * 60)));
              return (
                <div
                  key={z.id}
                  className={cn(
                    "flex flex-wrap items-center gap-x-3 gap-y-2 rounded-xl border p-3 transition-colors",
                    active ? "border-water/40 bg-water/8" : "hover:bg-muted/40",
                  )}
                >
                  <StatusDot tone={z.output_state === "on" ? "water" : z.output_state === "unknown" ? "destructive" : "muted"} live={active} />
                  <div className="min-w-0 flex-1">
                    <div className="flex items-center gap-2">
                      <span className="text-xs font-medium text-muted-foreground tabular-nums">#{z.id}</span>
                      <span className="truncate font-semibold">{z.name || "—"}</span>
                      {z.enabled === false && <Badge variant="muted">off</Badge>}
                    </div>
                    <div className="mt-0.5 flex items-center gap-2 text-xs">
                      <OutputBadge state={z.output_state} />
                      {active && <span className="font-bold tabular-nums text-water">{duration(rem)}</span>}
                    </div>
                  </div>
                  {canControl && (
                    <div className="flex w-full items-center gap-2 sm:w-auto">
                      <UnitInput
                        unit={t("unit.min")}
                        wrapperClassName="flex-1 sm:w-28 sm:flex-none"
                        inputMode="decimal"
                        min={0.5}
                        step={0.5}
                        max={max / 60}
                        value={dur}
                        onChange={(e) => setDurations({ ...durations, [z.id]: e.target.value })}
                        aria-label={`${t("dev.duration_min")} · ${z.name}`}
                      />
                      <Button onClick={() => cmd("zone_start", { object_id: z.id, duration_s: seconds })} aria-label={`${t("dev.start")} ${z.name}`}>
                        <Play /> {t("dev.start")}
                      </Button>
                      <Button variant="outline" onClick={() => cmd("zone_stop", { object_id: z.id })} aria-label={`${t("dev.stop_zone")} ${z.name}`}>
                        <Square /> <span className="hidden sm:inline">{t("dev.stop_zone")}</span>
                      </Button>
                    </div>
                  )}
                </div>
              );
            })}
            {d.zones.length === 0 && <EmptyState icon={Sprout} title={t("common.none")} />}
          </CardContent>
        </Card>
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("dev.programs")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-2">
            {d.programs.map((p) => (
              <div key={p.id} className={cn("flex flex-wrap items-center gap-3 rounded-xl border p-3 text-sm", p.running && "border-water/40 bg-water/8")}>
                <CalendarClock className="size-4 text-muted-foreground" aria-hidden />
                <div className="min-w-0 flex-1">
                  <div className="flex items-center gap-2">
                    <span className="truncate font-semibold">{progNames[p.id] ?? `#${p.id}`}</span>
                    {p.running && <Badge variant="water">{t("dev.running")}</Badge>}
                  </div>
                  <div className="text-xs text-muted-foreground">
                    {p.next_run ? new Date(p.next_run).toLocaleString(lang === "pl" ? "pl-PL" : "en-GB", { weekday: "short", day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" }) : "—"}
                  </div>
                </div>
                {canControl && (
                  <div className="flex gap-2">
                    <Button size="sm" onClick={() => cmd("program_start", { object_id: p.id })}>
                      <Play /> {t("dev.start")}
                    </Button>
                    <Button size="sm" variant="outline" onClick={() => cmd("program_stop", { object_id: p.id })} aria-label={`${t("dev.stop_zone")} ${progNames[p.id] ?? p.id}`}>
                      <Square /> <span className="hidden sm:inline">{t("dev.stop_zone")}</span>
                    </Button>
                  </div>
                )}
              </div>
            ))}
            {d.programs.length === 0 && <EmptyState icon={CalendarClock} title={t("common.none")} />}
          </CardContent>
        </Card>
        {d.alarms.length > 0 && (
          <Card className="border-destructive/30">
            <CardHeader>
              <CardTitle className="text-base">{t("nav.alarms")}</CardTitle>
            </CardHeader>
            <CardContent className="grid gap-2 text-sm">
              {d.alarms.map((a) => (
                <div key={`${a.code}-${a.id}`} className="flex flex-wrap items-center gap-2 rounded-xl border p-3">
                  <Badge variant={a.severity === "critical" ? "destructive" : "warning"}>{a.severity}</Badge>
                  <span className="font-semibold">{a.code}</span>
                  <span className="text-muted-foreground">{a.detail}</span>
                  <span className="flex-1" />
                  {a.acked ? (
                    <Badge variant="muted">ack</Badge>
                  ) : (
                    canControl && (
                      <Button size="sm" variant="outline" onClick={() => cmd("ack", { object_id: a.id })}>
                        {t("al.ack")}
                      </Button>
                    )
                  )}
                </div>
              ))}
            </CardContent>
          </Card>
        )}
      </div>
    </div>
  );
}
