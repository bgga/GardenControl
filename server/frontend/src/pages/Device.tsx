import { CalendarClock, CheckCheck, ChevronLeft, Octagon, Pencil, Play, RefreshCw, ShieldCheck, ShieldOff, Sprout, Square, Trash2 } from "lucide-react";
import { useEffect, useMemo, useState } from "react";
import { api, ApiError } from "@/lib/api";
import { errorText, sendCommand } from "@/lib/commands";
import { dateTime, duration, relative } from "@/lib/format";
import { useApi, useTick } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { Link, navigate } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import { dayRuleText, daysInMonth, monthDay, monthName } from "@/lib/schedule";
import { remainingNow, type ControllerConfig, type DayRule, type Device, type Program } from "@/lib/types";
import { LinkBadge, ModeBadge, OutputBadge, SimBadge } from "@/components/Badges";
import { EmptyState, PageHeader, Progress, StatusDot } from "@/components/Kit";
import { cn } from "@/lib/utils";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Dialog } from "@/components/ui/dialog";
import { Field, Input, Select } from "@/components/ui/input";
import { Switch } from "@/components/ui/switch";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

type Tab = "control" | "config" | "zones" | "commands";

interface ConfigResp {
  reported: { revision: number | null; config: ControllerConfig | null; at: number | null };
  inventory: { hard_limits?: Record<string, number> } | null;
  draft: null | { base_revision: number; status: string; detail: string; attempts: number; updated_at: number; config: ControllerConfig; base_config: ControllerConfig };
  zone_meta: Record<string, { flow_lpm: number | null; area_m2: number | null; color: string | null; map_points: number[][] | null }>;
}

export function DevicePage({ id }: { id: string }) {
  const { t, lang } = useT();
  const d = useStore((s) => s.devices.get(id));
  const user = useStore((s) => s.user);
  const [tab, setTab] = useState<Tab>("control");
  const [rename, setRename] = useState(false);
  const [forget, setForget] = useState(false);
  if (!d) return <Alert>{t("common.loading")}</Alert>;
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
                <Button variant="outline" size="sm" onClick={() => api.post(`devices/${id}/sync`).then(() => store.toast("ok", t("dev.sync")))}>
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
          { value: "config", label: t("dev.tab.config") },
          { value: "zones", label: t("dev.tab.zones") },
          { value: "commands", label: t("dev.tab.commands") },
        ]}
      />
      {tab === "control" && <Control d={d} canControl={user?.role !== "viewer" && d.adopted} />}
      {tab === "config" && <ConfigTab d={d} isAdmin={isAdmin} />}
      {tab === "zones" && <ZoneMetaTab d={d} isAdmin={isAdmin} />}
      {tab === "commands" && <CommandsTab id={id} />}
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
                      <div className="relative flex-1 sm:w-28 sm:flex-none">
                        <Input
                          type="number"
                          inputMode="decimal"
                          min={0.5}
                          step={0.5}
                          max={max / 60}
                          value={dur}
                          onChange={(e) => setDurations({ ...durations, [z.id]: e.target.value })}
                          className="pr-11"
                          aria-label={`${t("dev.duration_min")} · ${z.name}`}
                        />
                        <span className="pointer-events-none absolute inset-y-0 right-3 flex items-center text-xs text-muted-foreground">{t("unit.min")}</span>
                      </div>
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

function useProgramNames(id: string, rev: number | null) {
  const cfg = useApi<ConfigResp>(`devices/${id}/config`, [rev]);
  return useMemo(() => Object.fromEntries((cfg.data?.reported.config?.programs ?? []).map((p) => [p.id, p.name])), [cfg.data]);
}

// ---- configuration -------------------------------------------------------------------------------------------
function flatten(o: unknown, prefix = "", out: Record<string, string> = {}): Record<string, string> {
  if (o && typeof o === "object") {
    if (Array.isArray(o)) o.forEach((v, i) => flatten(v, `${prefix}[${i}]`, out));
    else for (const [k, v] of Object.entries(o)) if (k !== "revision") flatten(v, prefix ? `${prefix}.${k}` : k, out);
  } else out[prefix] = JSON.stringify(o);
  return out;
}

function ConfigTab({ d, isAdmin }: { d: Device; isAdmin: boolean }) {
  const { t, tr, lang } = useT();
  const c = useApi<ConfigResp>(`devices/${d.device_id}/config`, [d.config.reported_revision, d.config.draft?.status]);
  const [edit, setEdit] = useState<ControllerConfig | null>(null);
  const [fields, setFields] = useState<{ path: string; code: string }[]>([]);
  useEffect(() => setEdit(null), [d.config.reported_revision]);
  if (!c.data) return <p className="text-sm text-muted-foreground">{t("common.loading")}</p>;
  const { reported, draft } = c.data;
  if (!reported.config) return <Alert>{t("cfg.no_reported")}</Alert>;
  const base = draft ? draft.base_revision : reported.revision ?? 0;
  const run = async (fn: () => Promise<unknown>) => {
    try {
      await fn();
      setFields([]);
      store.toast("ok", t("common.saved"));
    } catch (e) {
      if (e instanceof ApiError && Array.isArray(e.body.fields)) setFields(e.body.fields as { path: string; code: string }[]);
      store.toast("error", errorText(lang, e));
    }
    c.reload();
  };
  const conflictRows = (() => {
    if (!draft || draft.status !== "conflict") return [];
    const b = flatten(draft.base_config), now = flatten(reported.config), mine = flatten(draft.config);
    const keys = new Set([...Object.keys(b), ...Object.keys(now), ...Object.keys(mine)]);
    return [...keys].filter((k) => b[k] !== now[k] || b[k] !== mine[k]).sort().map((k) => ({ k, b: b[k], now: now[k], mine: mine[k] }));
  })();
  return (
    <div className="grid gap-4">
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("cfg.reported", { rev: reported.revision ?? "—" })}</CardTitle>
        </CardHeader>
        <CardContent className="grid gap-2 text-sm">
          <ConfigSummary cfg={reported.config} />
          <p className="text-xs text-muted-foreground">
            {dateTime(reported.at, lang)} · {t("cfg.hardware_note")}
          </p>
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <div className="flex flex-wrap items-center gap-2">
            <CardTitle className="flex-1 text-base">{t("cfg.draft")}</CardTitle>
            {draft && (
              <Badge variant={draft.status === "conflict" || draft.status === "rejected" ? "destructive" : draft.status === "pending" ? "warning" : "info"}>
                {tr("cfg.draft_status", draft.status)} · {t("cfg.base")} {draft.base_revision}
              </Badge>
            )}
          </div>
        </CardHeader>
        <CardContent className="grid gap-3">
          {draft?.status === "conflict" && (
            <>
              <Alert kind="warn">{t("cfg.conflict_help")}</Alert>
              <Table>
                <THead>
                  <TR>
                    <TH>path</TH>
                    <TH>{t("cfg.base")}</TH>
                    <TH>{t("cfg.device_now")}</TH>
                    <TH>{t("cfg.yours")}</TH>
                  </TR>
                </THead>
                <TBody>
                  {conflictRows.map((r) => (
                    <TR key={r.k}>
                      <TD className="font-mono text-xs">{r.k}</TD>
                      <TD className="text-xs">{r.b ?? "—"}</TD>
                      <TD className={`text-xs ${r.now !== r.b ? "font-medium text-warning" : ""}`}>{r.now ?? "—"}</TD>
                      <TD className={`text-xs ${r.mine !== r.b ? "font-medium text-primary" : ""}`}>{r.mine ?? "—"}</TD>
                    </TR>
                  ))}
                </TBody>
              </Table>
            </>
          )}
          {draft?.status === "rejected" && draft.detail && <Alert kind="error">{t("cfg.field_errors")} {draft.detail}</Alert>}
          {fields.length > 0 && (
            <Alert kind="error">
              {t("cfg.field_errors")}
              <ul className="list-disc pl-5">
                {fields.map((f) => (
                  <li key={f.path} className="font-mono text-xs">
                    {f.path}: {f.code}
                  </li>
                ))}
              </ul>
            </Alert>
          )}
          {isAdmin && !edit && (
            <div className="flex flex-wrap gap-2">
              <Button variant="outline" onClick={() => setEdit(structuredClone(draft ? draft.config : reported.config!))}>
                {t("cfg.edit")}
              </Button>
              {draft && draft.status !== "conflict" && <Button onClick={() => run(() => api.post(`devices/${d.device_id}/config/draft/apply`))}>{t("cfg.apply")}</Button>}
              {draft?.status === "conflict" && <Button onClick={() => run(() => api.post(`devices/${d.device_id}/config/draft/rebase`))}>{t("cfg.rebase")}</Button>}
              {draft && (
                <Button variant="ghost" onClick={() => run(() => api.del(`devices/${d.device_id}/config/draft`))}>
                  {t("cfg.discard")}
                </Button>
              )}
            </div>
          )}
          {edit && (
            <ConfigEditor
              cfg={edit}
              onChange={setEdit}
              onCancel={() => setEdit(null)}
              onSave={() =>
                run(async () => {
                  await api.put(`devices/${d.device_id}/config/draft`, { base_revision: base, config: edit });
                  setEdit(null);
                })
              }
            />
          )}
        </CardContent>
      </Card>
    </div>
  );
}

const DAYS_PL = ["Pn", "Wt", "Śr", "Cz", "Pt", "So", "Nd"];
const DAYS_EN = ["Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"];

function ConfigSummary({ cfg }: { cfg: ControllerConfig }) {
  const { t, lang } = useT();
  const days = lang === "pl" ? DAYS_PL : DAYS_EN;
  return (
    <div className="grid gap-2">
      <div>
        {t("cfg.adjust")}: <b>{cfg.adjust_pct}%</b>
      </div>
      {cfg.adjust_monthly?.enabled && (
        <div className="text-xs">
          {t("cfg.adjust_monthly")}: {cfg.adjust_monthly.pct.map((v, i) => `${monthName(i + 1, lang)} ${v}%`).join(" · ")}
        </div>
      )}
      <div className="flex flex-wrap gap-1">
        {cfg.zones.map((z) => (
          <Badge key={z.id} variant={z.enabled ? "secondary" : "muted"}>
            #{z.id} {z.name} · {duration(z.default_s)}/{duration(z.max_s)}
            {z.adjust_pct !== undefined && z.adjust_pct !== 100 ? ` · ${z.adjust_pct}%` : ""}
          </Badge>
        ))}
      </div>
      {cfg.programs.map((p) => (
        <div key={p.id} className="text-xs">
          <b>{p.name}</b> {p.enabled ? "" : "(off)"} · {dayRuleText(p, days, lang)} · {p.start_times.join(", ")} ·{" "}
          {p.steps.map((s) => `#${s.zone_id} ${duration(s.duration_s)}`).join(" → ")}
        </div>
      ))}
    </div>
  );
}

function ConfigEditor({ cfg, onChange, onSave, onCancel }: { cfg: ControllerConfig; onChange: (c: ControllerConfig) => void; onSave: () => void; onCancel: () => void }) {
  const { t, lang } = useT();
  const days = lang === "pl" ? DAYS_PL : DAYS_EN;
  const upd = (fn: (c: ControllerConfig) => void) => {
    const n = structuredClone(cfg);
    fn(n);
    onChange(n);
  };
  const maxStep = cfg.limits?.zone_max_s ?? 1800;
  return (
    <div className="grid gap-4">
      <Field label={t("cfg.adjust")}>
        <Input type="number" min={0} max={200} value={cfg.adjust_pct} onChange={(e) => upd((c) => (c.adjust_pct = Number(e.target.value)))} className="w-32" />
      </Field>
      {cfg.adjust_monthly && (
        <div className="grid gap-2">
          <label className="flex items-center gap-2 text-sm">
            <Switch checked={cfg.adjust_monthly.enabled} onChange={(v) => upd((c) => (c.adjust_monthly!.enabled = v))} label={t("cfg.adjust_monthly")} />
            {t("cfg.adjust_monthly")}
          </label>
          {cfg.adjust_monthly.enabled && (
            <div className="grid grid-cols-3 gap-2 sm:grid-cols-6">
              {cfg.adjust_monthly.pct.map((v, i) => (
                <Field key={i} label={`${monthName(i + 1, lang)} [%]`}>
                  <Input type="number" min={0} max={200} value={v} onChange={(e) => upd((c) => (c.adjust_monthly!.pct[i] = Number(e.target.value)))} />
                </Field>
              ))}
            </div>
          )}
          <p className="text-xs text-muted-foreground">{t("cfg.adjust_note")}</p>
        </div>
      )}
      <div className="grid gap-2">
        <h4 className="text-sm font-semibold">{t("dev.zones")}</h4>
        {cfg.zones.map((z, i) => (
          <div key={z.id} className="grid grid-cols-2 items-end gap-2 rounded-lg border p-2 sm:grid-cols-[auto_1fr_auto_auto_auto_auto]">
            <span className="text-xs text-muted-foreground">
              #{z.id} · {z.output.driver}:{z.output.channel}
            </span>
            <Field label={t("common.name")}>
              <Input value={z.name} maxLength={32} onChange={(e) => upd((c) => (c.zones[i].name = e.target.value))} />
            </Field>
            <Field label={t("cfg.default_s")}>
              <Input type="number" min={1} value={z.default_s} onChange={(e) => upd((c) => (c.zones[i].default_s = Number(e.target.value)))} className="w-24" />
            </Field>
            <Field label={t("cfg.max_s")}>
              <Input type="number" min={1} max={maxStep} value={z.max_s} onChange={(e) => upd((c) => (c.zones[i].max_s = Number(e.target.value)))} className="w-24" />
            </Field>
            {z.adjust_pct !== undefined && (
              <Field label={t("cfg.zone_adjust")}>
                <Input type="number" min={0} max={200} value={z.adjust_pct} onChange={(e) => upd((c) => (c.zones[i].adjust_pct = Number(e.target.value)))} className="w-24" />
              </Field>
            )}
            <label className="flex items-center gap-2 pb-2 text-sm">
              <Switch checked={z.enabled} onChange={(v) => upd((c) => (c.zones[i].enabled = v))} label={t("cfg.enabled")} />
              {t("cfg.enabled")}
            </label>
          </div>
        ))}
      </div>
      <div className="grid gap-2">
        <div className="flex items-center gap-2">
          <h4 className="flex-1 text-sm font-semibold">{t("dev.programs")}</h4>
          <Button
            size="sm"
            variant="outline"
            onClick={() =>
              upd((c) => {
                const id = Math.max(0, ...c.programs.map((p) => p.id)) + 1;
                c.programs.push({ id, name: `Program ${id}`, enabled: false, weekdays: [1, 3, 5], start_times: ["06:00"], steps: c.zones[0] ? [{ zone_id: c.zones[0].id, duration_s: 300 }] : [] });
              })
            }
          >
            {t("cfg.add_program")}
          </Button>
        </div>
        {cfg.programs.map((p: Program, i) => (
          <div key={p.id} className="grid gap-2 rounded-lg border p-3">
            <div className="flex flex-wrap items-end gap-2">
              <Field label={t("common.name")}>
                <Input value={p.name} maxLength={32} onChange={(e) => upd((c) => (c.programs[i].name = e.target.value))} />
              </Field>
              <label className="flex items-center gap-2 pb-2 text-sm">
                <Switch checked={p.enabled} onChange={(v) => upd((c) => (c.programs[i].enabled = v))} label={t("cfg.enabled")} />
                {t("cfg.enabled")}
              </label>
              <span className="flex-1" />
              <Button size="sm" variant="ghost" onClick={() => upd((c) => c.programs.splice(i, 1))} aria-label={t("common.delete")}>
                <Trash2 />
              </Button>
            </div>
            {cfg.adjust_monthly && <DayRuleFields p={p} onChange={(fn) => upd((c) => fn(c.programs[i]))} />}
            {(p.day_rule ?? "weekdays") === "weekdays" && (
              <div className="flex flex-wrap items-center gap-1" role="group" aria-label={t("cfg.weekdays")}>
                <span className="mr-1 text-xs text-muted-foreground">{t("cfg.weekdays")}</span>
                {days.map((dn, di) => {
                  const on = p.weekdays.includes(di + 1);
                  return (
                    <button
                      key={dn}
                      type="button"
                      aria-pressed={on}
                      onClick={() => upd((c) => (c.programs[i].weekdays = on ? p.weekdays.filter((w) => w !== di + 1) : [...p.weekdays, di + 1].sort()))}
                      className={`h-7 w-8 cursor-pointer rounded-md text-xs ${on ? "bg-primary text-primary-foreground" : "bg-muted"}`}
                    >
                      {dn}
                    </button>
                  );
                })}
              </div>
            )}
            <div className="flex flex-wrap items-center gap-2">
              <span className="text-xs text-muted-foreground">{t("cfg.start_times")}</span>
              {p.start_times.map((st, si) => (
                <span key={si} className="flex items-center gap-1">
                  <Input type="time" value={st} onChange={(e) => upd((c) => (c.programs[i].start_times[si] = e.target.value))} className="w-28" />
                  <Button size="icon" variant="ghost" onClick={() => upd((c) => c.programs[i].start_times.splice(si, 1))} aria-label={t("common.delete")}>
                    <Trash2 />
                  </Button>
                </span>
              ))}
              <Button size="sm" variant="outline" onClick={() => upd((c) => c.programs[i].start_times.push("06:00"))}>
                {t("cfg.add_time")}
              </Button>
            </div>
            <div className="grid gap-1">
              <span className="text-xs text-muted-foreground">{t("cfg.steps")}</span>
              {p.steps.map((s, si) => (
                <div key={si} className="flex flex-wrap items-center gap-2">
                  <span className="w-5 text-xs">{si + 1}.</span>
                  <Select value={s.zone_id} onChange={(e) => upd((c) => (c.programs[i].steps[si].zone_id = Number(e.target.value)))} className="w-40" aria-label={t("common.zone")}>
                    {cfg.zones.map((z) => (
                      <option key={z.id} value={z.id}>
                        #{z.id} {z.name}
                      </option>
                    ))}
                  </Select>
                  <Input type="number" min={1} max={maxStep} value={s.duration_s} onChange={(e) => upd((c) => (c.programs[i].steps[si].duration_s = Number(e.target.value)))} className="w-24" aria-label={t("dev.duration_s")} />
                  <span className="text-xs text-muted-foreground">{duration(s.duration_s)}</span>
                  <Button size="icon" variant="ghost" onClick={() => upd((c) => c.programs[i].steps.splice(si, 1))} aria-label={t("common.delete")}>
                    <Trash2 />
                  </Button>
                </div>
              ))}
              <Button size="sm" variant="outline" className="w-fit" onClick={() => upd((c) => c.programs[i].steps.push({ zone_id: c.zones[0]?.id ?? 1, duration_s: 300 }))} disabled={!cfg.zones.length}>
                {t("cfg.add_step")}
              </Button>
            </div>
          </div>
        ))}
      </div>
      <div className="flex justify-end gap-2">
        <Button variant="outline" onClick={onCancel}>
          {t("common.cancel")}
        </Button>
        <Button onClick={onSave}>{t("cfg.save_draft")}</Button>
      </div>
    </div>
  );
}

/** Watering-day rule and season (ADR-047). Shown only for controllers whose configuration has these fields. */
function DayRuleFields({ p, onChange }: { p: Program; onChange: (fn: (p: Program) => void) => void }) {
  const { t, lang } = useT();
  const rule = p.day_rule ?? "weekdays";
  const seasonal = !!(p.season_from || p.season_to);
  const monthDayInput = (key: "season_from" | "season_to") => {
    const v = p[key] || "01-01";
    const [m, d] = [Number(v.slice(0, 2)), Number(v.slice(3))];
    const label = t(`cfg.${key}`);
    return (
      <span className="flex items-center gap-1">
        <span className="text-xs text-muted-foreground">{label}</span>
        <Select value={d} onChange={(e) => onChange((x) => (x[key] = monthDay(m, Number(e.target.value))))} className="w-24" aria-label={`${label}: ${t("cfg.day")}`}>
          {Array.from({ length: daysInMonth(m) }, (_, i) => (
            <option key={i} value={i + 1}>
              {i + 1}
            </option>
          ))}
        </Select>
        <Select value={m} onChange={(e) => onChange((x) => (x[key] = monthDay(Number(e.target.value), d)))} className="w-24" aria-label={`${label}: ${t("cfg.month")}`}>
          {Array.from({ length: 12 }, (_, i) => (
            <option key={i} value={i + 1}>
              {monthName(i + 1, lang)}
            </option>
          ))}
        </Select>
      </span>
    );
  };
  return (
    <div className="grid gap-2">
      <div className="flex flex-wrap items-end gap-2">
        <Field label={t("cfg.day_rule")}>
          <Select
            value={rule}
            className="w-52"
            onChange={(e) =>
              onChange((x) => {
                x.day_rule = e.target.value as DayRule;
                if (x.day_rule === "interval" && !x.interval_start) x.interval_start = new Date().toLocaleDateString("sv-SE");
              })
            }
          >
            {(["weekdays", "interval", "odd", "even"] as const).map((r) => (
              <option key={r} value={r}>
                {t(`cfg.rule.${r}`)}
              </option>
            ))}
          </Select>
        </Field>
        {rule === "interval" && (
          <>
            <Field label={t("cfg.interval_days")}>
              <Input type="number" min={2} max={30} value={p.interval_days ?? 2} onChange={(e) => onChange((x) => (x.interval_days = Number(e.target.value)))} className="w-24" />
            </Field>
            <Field label={t("cfg.interval_start")}>
              <Input type="date" value={p.interval_start ?? ""} onChange={(e) => onChange((x) => (x.interval_start = e.target.value))} className="w-40" />
            </Field>
          </>
        )}
      </div>
      <div className="flex min-h-9 flex-wrap items-center gap-3">
        <label className="flex items-center gap-2 text-sm">
          <Switch
            checked={seasonal}
            onChange={(v) =>
              onChange((x) => {
                x.season_from = v ? "05-01" : "";
                x.season_to = v ? "09-30" : "";
              })
            }
            label={t("cfg.season")}
          />
          {t("cfg.season")}
        </label>
        {seasonal && monthDayInput("season_from")}
        {seasonal && monthDayInput("season_to")}
      </div>
    </div>
  );
}

function ZoneMetaTab({ d, isAdmin }: { d: Device; isAdmin: boolean }) {
  const { t, lang } = useT();
  const c = useApi<ConfigResp>(`devices/${d.device_id}/config`);
  const [vals, setVals] = useState<Record<number, { flow: string; area: string; color: string }>>({});
  useEffect(() => {
    if (!c.data) return;
    const v: Record<number, { flow: string; area: string; color: string }> = {};
    for (const z of d.zones) {
      const m = c.data.zone_meta[String(z.id)];
      v[z.id] = { flow: m?.flow_lpm?.toString() ?? "", area: m?.area_m2?.toString() ?? "", color: m?.color ?? "#16a34a" };
    }
    setVals(v);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [c.data]);
  const save = async (zid: number) => {
    const v = vals[zid];
    try {
      await api.put(`devices/${d.device_id}/zones/${zid}/meta`, {
        flow_lpm: v.flow === "" ? null : Number(v.flow),
        area_m2: v.area === "" ? null : Number(v.area),
        color: v.color,
        map_points: c.data?.zone_meta[String(zid)]?.map_points ?? null,
      });
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  return (
    <Card>
      <CardContent className="grid gap-2 pt-4">
        <Alert>{t("zm.hint")}</Alert>
        {d.zones.map((z) => (
          <div key={z.id} className="flex flex-wrap items-end gap-2 rounded-lg border p-2">
            <span className="min-w-28 flex-1 font-medium">
              #{z.id} {z.name}
            </span>
            <Field label={t("zm.flow")}>
              <Input type="number" min={0} step="0.1" value={vals[z.id]?.flow ?? ""} disabled={!isAdmin} onChange={(e) => setVals({ ...vals, [z.id]: { ...vals[z.id], flow: e.target.value } })} className="w-28" />
            </Field>
            <Field label={t("zm.area")}>
              <Input type="number" min={0} step="0.1" value={vals[z.id]?.area ?? ""} disabled={!isAdmin} onChange={(e) => setVals({ ...vals, [z.id]: { ...vals[z.id], area: e.target.value } })} className="w-28" />
            </Field>
            <Field label={t("zm.color")}>
              <Input type="color" value={vals[z.id]?.color ?? "#16a34a"} disabled={!isAdmin} onChange={(e) => setVals({ ...vals, [z.id]: { ...vals[z.id], color: e.target.value } })} className="w-16" />
            </Field>
            {isAdmin && <Button onClick={() => save(z.id)}>{t("common.save")}</Button>}
          </div>
        ))}
      </CardContent>
    </Card>
  );
}

function CommandsTab({ id }: { id: string }) {
  const { t, tr, lang } = useT();
  const last = useStore((s) => s.lastCommand);
  const c = useApi<{ commands: { request_id: string; command: string; args: { object_id: number }; channel: string; status: string; result: string; created_at: number; username: string | null }[] }>(
    `commands?device_id=${id}&limit=100`,
    [last?.request_id],
  );
  return (
    <Card>
      <CardContent className="pt-4">
        <Table>
          <THead>
            <TR>
              <TH>{t("common.time")}</TH>
              <TH>{t("common.details")}</TH>
              <TH>{t("cmd.channel")}</TH>
              <TH>{t("common.status")}</TH>
              <TH>{t("cmd.result")}</TH>
              <TH>{t("cmd.user")}</TH>
            </TR>
          </THead>
          <TBody>
            {(c.data?.commands ?? []).map((x) => (
              <TR key={x.request_id}>
                <TD className="whitespace-nowrap">{dateTime(x.created_at, lang)}</TD>
                <TD>
                  {x.command} {x.args.object_id ? `#${x.args.object_id}` : ""}
                </TD>
                <TD>{x.channel || "—"}</TD>
                <TD>{tr("cmd.status", x.status)}</TD>
                <TD className="font-mono text-xs">{x.result}</TD>
                <TD>{x.username ?? "—"}</TD>
              </TR>
            ))}
          </TBody>
        </Table>
      </CardContent>
    </Card>
  );
}
