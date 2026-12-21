import { CalendarClock, CalendarDays, Clock, Droplets, ListOrdered, Pencil, Repeat2, Send, SlidersHorizontal, Sprout, Timer } from "lucide-react";
import { useState } from "react";
import { api, ApiError } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { dateTime, dayTime, durationText, number } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { adjustedSeconds, controllerMonth, dayRuleText, monthAdjustPct, monthName } from "@/lib/schedule";
import { scaleOf, sensorUnit, type SensorType } from "@/lib/sensors";
import { store } from "@/lib/store";
import type { ControllerConfig, Device, Program } from "@/lib/types";
import { EmptyState, StatCard } from "@/components/Kit";
import { Loading, LoadError } from "@/components/LoadError";
import { cn } from "@/lib/utils";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { WEEKDAYS, type ConfigResp, type Draft } from "./config";
import { ConfigEditor } from "./ConfigEditor";

interface FieldError { path: string; code: string }
interface Edit { config: ControllerConfig; base_revision: number; base_config: ControllerConfig }

export function ConfigTab({ d, isAdmin }: { d: Device; isAdmin: boolean }) {
  const { t, tr, lang } = useT();
  const c = useApi<ConfigResp>(`devices/${d.device_id}/config`, [d.config.reported_revision, d.config.draft?.status]);
  // An edit remembers what it started from. When the controller changes meanwhile, it is not lost: the server keeps it as
  // a draft in conflict and the versions can be compared (audit S-29).
  const [edit, setEdit] = useState<Edit | null>(null);
  const [fields, setFields] = useState<FieldError[]>([]);
  if (!c.data) return <Loading q={c} />;
  const { reported, draft } = c.data;
  const cfg = reported.config;
  if (!cfg) return <Alert>{t("cfg.no_reported")}</Alert>;
  const run = async (fn: () => Promise<unknown>) => {
    try {
      await fn();
      setFields([]);
      store.toast("ok", t("common.saved"));
    } catch (e) {
      if (e instanceof ApiError && Array.isArray(e.body.fields)) setFields(e.body.fields as FieldError[]);
      store.toast("error", errorText(lang, e));
    }
    c.reload();
  };
  const draftPath = `devices/${d.device_id}/config/draft`;
  const errors = fields.length > 0 && (
    <Alert kind="error">
      {t("cfg.field_errors")}
      <ul className="list-disc pl-5">
        {fields.map((f) => (
          <li key={f.path} className="font-mono text-xs">
            {f.path}: {tr("cfg.fe", f.code)}
          </li>
        ))}
      </ul>
    </Alert>
  );
  if (edit) {
    return (
      <div className="grid gap-4">
        {errors}
        {reported.revision !== null && reported.revision !== edit.base_revision && <Alert kind="warn">{t("cfg.changed_meanwhile")}</Alert>}
        <ConfigEditor
          cfg={edit.config}
          sensors={{
            types: c.data.inventory?.sensor_types ?? [], max: c.data.inventory?.hard_limits?.max_sensors ?? 8,
            live: d.sensors ?? [], saved: cfg.sensors ?? [],
          }}
          onChange={(config) => setEdit({ ...edit, config })}
          onCancel={() => setEdit(null)}
          onSave={() =>
            run(async () => {
              await api.put(draftPath, edit);
              setEdit(null);
            })
          }
        />
      </div>
    );
  }
  return (
    <div className="grid gap-4">
      <LoadError q={c} />
      {errors}
      {draft && (
        <DraftCard
          draft={draft}
          now={cfg}
          isAdmin={isAdmin}
          onEdit={() => setEdit({ config: structuredClone(draft.config), base_revision: draft.base_revision, base_config: draft.base_config })}
          onApply={() => run(() => api.post(`${draftPath}/apply`))}
          onRebase={() => run(() => api.post(`${draftPath}/rebase`))}
          onDiscard={() => run(() => api.del(draftPath))}
        />
      )}
      <div className="flex flex-wrap items-center gap-x-4 gap-y-2">
        <div className="min-w-0 flex-1">
          <h2 className="text-lg font-semibold">{t("cfg.reported")}</h2>
          <p className="text-xs text-muted-foreground">{t("cfg.reported_at", { rev: reported.revision ?? "—", at: dateTime(reported.at, lang) })}</p>
        </div>
        {isAdmin && !draft && (
          <Button variant="outline" onClick={() => setEdit({ config: structuredClone(cfg), base_revision: reported.revision ?? 0, base_config: cfg })}>
            <Pencil /> {t("cfg.edit_config")}
          </Button>
        )}
      </div>
      <Overview d={d} cfg={cfg} />
      <Programs d={d} cfg={cfg} />
      <div className="grid items-start gap-4 xl:grid-cols-3">
        <Zones cfg={cfg} />
        <Adjustments cfg={cfg} />
      </div>
      {(cfg.sensors ?? []).length > 0 && <Sensors cfg={cfg} types={c.data.inventory?.sensor_types ?? []} />}
      <p className="text-xs text-muted-foreground">{t("cfg.hardware_note")}</p>
    </div>
  );
}

// ---- draft -----------------------------------------------------------------------------------------------------
function flatten(o: unknown, prefix = "", out: Record<string, string> = {}): Record<string, string> {
  if (o && typeof o === "object") {
    if (Array.isArray(o)) o.forEach((v, i) => flatten(v, `${prefix}[${i}]`, out));
    else for (const [k, v] of Object.entries(o)) if (k !== "revision") flatten(v, prefix ? `${prefix}.${k}` : k, out);
  } else out[prefix] = JSON.stringify(o);
  return out;
}

function DraftCard({ draft, now, isAdmin, onEdit, onApply, onRebase, onDiscard }: {
  draft: Draft; now: ControllerConfig; isAdmin: boolean; onEdit: () => void; onApply: () => void; onRebase: () => void; onDiscard: () => void;
}) {
  const { t, tr } = useT();
  const conflict = draft.status === "conflict";
  const bad = conflict || draft.status === "rejected";
  return (
    <Card className={cn(bad ? "border-destructive/40" : draft.status === "pending" ? "border-warning/60" : "border-info/40")}>
      <CardHeader>
        <div className="flex flex-wrap items-center gap-2">
          <CardTitle className="text-base">{t("cfg.draft")}</CardTitle>
          <Badge variant={bad ? "destructive" : draft.status === "pending" ? "warning" : "info"}>{tr("cfg.draft_status", draft.status)}</Badge>
          <span className="text-xs text-muted-foreground">
            {t("cfg.base")} {draft.base_revision}
          </span>
        </div>
      </CardHeader>
      <CardContent className="grid gap-3">
        {draft.status === "draft" && <p className="text-sm text-muted-foreground">{t("cfg.draft_help")}</p>}
        {conflict && (
          <>
            <Alert kind="warn">{t("cfg.conflict_help")}</Alert>
            <ConflictTable draft={draft} now={now} />
          </>
        )}
        {draft.status === "rejected" && draft.detail && (
          <Alert kind="error">
            {t("cfg.field_errors")} {draft.detail}
          </Alert>
        )}
        {isAdmin && (
          <div className="flex flex-wrap gap-2">
            {conflict ? (
              <Button onClick={onRebase}>{t("cfg.rebase")}</Button>
            ) : (
              <Button onClick={onApply}>
                <Send /> {t("cfg.apply")}
              </Button>
            )}
            <Button variant="outline" onClick={onEdit}>
              <Pencil /> {t("cfg.edit")}
            </Button>
            <Button variant="ghost" onClick={onDiscard}>
              {t("cfg.discard")}
            </Button>
          </div>
        )}
      </CardContent>
    </Card>
  );
}

function ConflictTable({ draft, now }: { draft: Draft; now: ControllerConfig }) {
  const { t } = useT();
  const b = flatten(draft.base_config), dev = flatten(now), mine = flatten(draft.config);
  const keys = [...new Set([...Object.keys(b), ...Object.keys(dev), ...Object.keys(mine)])].filter((k) => b[k] !== dev[k] || b[k] !== mine[k]).sort();
  return (
    <Table>
      <THead>
        <TR>
          <TH>{t("cfg.field")}</TH>
          <TH>{t("cfg.base")}</TH>
          <TH>{t("cfg.device_now")}</TH>
          <TH>{t("cfg.yours")}</TH>
        </TR>
      </THead>
      <TBody>
        {keys.map((k) => (
          <TR key={k}>
            <TD className="font-mono text-xs">{k}</TD>
            <TD className="text-xs">{b[k] ?? "—"}</TD>
            <TD className={cn("text-xs", dev[k] !== b[k] && "font-medium text-warning")}>{dev[k] ?? "—"}</TD>
            <TD className={cn("text-xs", mine[k] !== b[k] && "font-medium text-primary")}>{mine[k] ?? "—"}</TD>
          </TR>
        ))}
      </TBody>
    </Table>
  );
}

// ---- read-only view --------------------------------------------------------------------------------------------
function Overview({ d, cfg }: { d: Device; cfg: ControllerConfig }) {
  const { t, tr, lang } = useT();
  const next = d.programs.filter((p) => p.next_run).sort((a, b) => Date.parse(a.next_run!) - Date.parse(b.next_run!))[0];
  const at = next?.next_run ? new Date(next.next_run) : null;
  const month = controllerMonth(cfg);
  // Schedules run only in automatic mode; the planned start alone would look as if the garden were covered.
  const stopped = !!d.state?.mode && d.state.mode !== "auto";
  const on = (list: { enabled: boolean }[]) => t("cfg.n_of", { n: list.filter((x) => x.enabled).length, all: list.length });
  return (
    <div className="grid grid-cols-2 gap-3 xl:grid-cols-4">
      <StatCard
        className="col-span-2 sm:col-span-1"
        wrapSub
        icon={CalendarClock}
        tone={stopped ? "warning" : at ? "primary" : "muted"}
        label={t("dash.kpi.next")}
        value={at ? dayTime(at.getTime() / 1000, lang) : t("common.none")}
        sub={stopped ? t("cfg.schedule_stopped", { mode: tr("mode", d.state?.mode) }) : cfg.programs.find((p) => p.id === next?.id)?.name}
      />
      <StatCard icon={ListOrdered} tone="primary" label={t("cfg.programs_on")} value={on(cfg.programs)} />
      <StatCard icon={Sprout} tone="primary" label={t("cfg.zones_on")} value={on(cfg.zones)} />
      <StatCard
        className="col-span-2 sm:col-span-1"
        wrapSub
        icon={SlidersHorizontal}
        tone={monthAdjustPct(cfg, month) === 100 ? "muted" : "info"}
        label={t("cfg.adjust_now", { month: monthName(month, lang) })}
        value={`${number(monthAdjustPct(cfg, month), lang)}%`}
        sub={cfg.adjust_monthly?.enabled ? t("cfg.adjust_split", { global: cfg.adjust_pct, month: cfg.adjust_monthly.pct[month - 1] }) : undefined}
      />
    </div>
  );
}

function Programs({ d, cfg }: { d: Device; cfg: ControllerConfig }) {
  const { t } = useT();
  return (
    <Card>
      <CardHeader>
        <CardTitle className="text-base">{t("dev.programs")}</CardTitle>
      </CardHeader>
      <CardContent className="py-0">
        {cfg.programs.map((p) => (
          <ProgramRow key={p.id} p={p} cfg={cfg} live={d.programs.find((x) => x.id === p.id)} />
        ))}
        {cfg.programs.length === 0 && <EmptyState icon={CalendarClock} title={t("common.none")} />}
      </CardContent>
    </Card>
  );
}

const Fact = ({ icon: Icon, children }: { icon: typeof Clock; children: React.ReactNode }) => (
  <div className="flex items-start gap-2.5 text-sm">
    <Icon className="mt-0.5 size-4 shrink-0 text-muted-foreground" aria-hidden />
    <div className="min-w-0">{children}</div>
  </div>
);

function ProgramRow({ p, cfg, live }: { p: Program; cfg: ControllerConfig; live?: Device["programs"][number] }) {
  const { t, lang } = useT();
  const days = WEEKDAYS[lang];
  const month = controllerMonth(cfg);
  const zone = (id: number) => cfg.zones.find((z) => z.id === id);
  const active = p.steps.filter((s) => zone(s.zone_id)?.enabled);
  const base = active.reduce((a, s) => a + s.duration_s, 0);
  const now = active.reduce((a, s) => a + adjustedSeconds(cfg, s, month), 0);
  const interleaved = p.interleave && active.length > 1 && active.some((s) => zone(s.zone_id)?.cycle_s);
  return (
    <section className="grid gap-x-8 gap-y-4 border-b py-5 last:border-0 lg:grid-cols-[17rem_1fr]" aria-label={p.name}>
      <div className={cn("grid content-start gap-2.5", !p.enabled && "opacity-65")}>
        <div className="flex flex-wrap items-center gap-2">
          <h4 className="min-w-0 truncate text-base font-semibold">{p.name}</h4>
          {live?.running ? <Badge variant="water">{t("dev.running")}</Badge> : <Badge variant={p.enabled ? "success" : "muted"}>{t(p.enabled ? "cfg.on" : "cfg.off")}</Badge>}
        </div>
        <Fact icon={Clock}>
          <span className="text-lg leading-5 font-semibold tabular-nums">{p.start_times.join("  ·  ") || t("cfg.no_start")}</span>
        </Fact>
        <Fact icon={CalendarDays}>
          {(p.day_rule ?? "weekdays") === "weekdays" && !p.season_from ? (
            <>
              <span className="sr-only">{dayRuleText(p, days, lang)}</span>
              <span className="flex gap-1" aria-hidden>
                {days.map((name, i) => (
                  <span key={name} className={cn("inline-flex h-5 w-6.5 items-center justify-center rounded text-[0.6875rem] font-semibold", p.weekdays.includes(i + 1) ? "bg-primary/15 text-primary" : "text-muted-foreground/60")}>
                    {name}
                  </span>
                ))}
              </span>
            </>
          ) : (
            dayRuleText(p, days, lang)
          )}
        </Fact>
        <Fact icon={Timer}>
          {t("cfg.total", { t: durationText(base) })}
          {now !== base && <div className="text-xs text-muted-foreground">{t("cfg.total_adjusted", { month: monthName(month, lang), t: durationText(now) })}</div>}
        </Fact>
        {interleaved && <Fact icon={Repeat2}>{t("cfg.interleaved")}</Fact>}
      </div>
      <ol className={cn("gap-8 sm:columns-2 lg:columns-1 xl:columns-2", !p.enabled && "opacity-65")}>
        {p.steps.map((s, i) => {
          const z = zone(s.zone_id);
          return (
            <li key={i} className="flex break-inside-avoid items-baseline gap-2 border-b border-dashed py-1.5 text-sm">
              <span className="w-5 shrink-0 text-xs text-muted-foreground tabular-nums">{i + 1}.</span>
              <span className={cn("min-w-0 flex-1 truncate font-medium", z?.enabled === false && "text-muted-foreground line-through")}>{z?.name || `#${s.zone_id}`}</span>
              <span className="shrink-0 text-muted-foreground tabular-nums">{z?.enabled === false ? t("cfg.step_skipped") : durationText(s.duration_s)}</span>
            </li>
          );
        })}
      </ol>
    </section>
  );
}

function Zones({ cfg }: { cfg: ControllerConfig }) {
  const { t } = useT();
  const soak = (z: ControllerConfig["zones"][number]) => (z.cycle_s ? t("cfg.cycle_value", { c: durationText(z.cycle_s), s: durationText(z.soak_s) }) : "—");
  const anySoak = cfg.zones.some((z) => z.cycle_s);
  const anyAdjust = cfg.zones.some((z) => z.adjust_pct !== undefined);
  return (
    <Card className="xl:col-span-2">
      <CardHeader>
        <CardTitle className="text-base">{t("dev.zones")}</CardTitle>
      </CardHeader>
      <CardContent className="px-2 pb-3">
        <Table>
          <THead>
            <TR>
              <TH>{t("common.zone")}</TH>
              <TH>{t("cfg.default_time")}</TH>
              <TH className="hidden sm:table-cell">{t("cfg.max_time")}</TH>
              {anySoak && <TH className="hidden md:table-cell">{t("cfg.cycle_soak")}</TH>}
              {anyAdjust && <TH className="text-right">{t("cfg.zone_adjust_short")}</TH>}
            </TR>
          </THead>
          <TBody>
            {cfg.zones.map((z) => (
              <TR key={z.id} className={cn(!z.enabled && "text-muted-foreground")}>
                <TD>
                  <div className="flex items-baseline gap-2">
                    <span className="w-4 shrink-0 text-xs text-muted-foreground">{z.id}</span>
                    <span className="flex min-w-0 flex-wrap items-center gap-x-2 gap-y-1">
                      <span className="font-semibold [overflow-wrap:anywhere]">{z.name || "—"}</span>
                      {!z.enabled && <Badge variant="muted">{t("cfg.zone_off")}</Badge>}
                    </span>
                  </div>
                </TD>
                <TD className="whitespace-nowrap">
                  {durationText(z.default_s)}
                  <div className="text-xs text-muted-foreground sm:hidden">{t("cfg.max_short", { t: durationText(z.max_s) })}</div>
                </TD>
                <TD className="hidden whitespace-nowrap sm:table-cell">{durationText(z.max_s)}</TD>
                {anySoak && <TD className="hidden whitespace-nowrap md:table-cell">{soak(z)}</TD>}
                {anyAdjust && <TD className={cn("text-right", (z.adjust_pct ?? 100) === 100 ? "text-muted-foreground" : "font-bold")}>{z.adjust_pct ?? 100}%</TD>}
              </TR>
            ))}
          </TBody>
        </Table>
        {cfg.zones.length === 0 && <EmptyState icon={Droplets} title={t("common.none")} />}
      </CardContent>
    </Card>
  );
}

function Sensors({ cfg, types }: { cfg: ControllerConfig; types: SensorType[] }) {
  const { t, tr, lang } = useT();
  const zone = (id: number) => cfg.zones.find((z) => z.id === id)?.name || `#${id}`;
  return (
    <Card>
      <CardHeader>
        <CardTitle className="text-base">{t("dev.tab.sensors")}</CardTitle>
      </CardHeader>
      <CardContent className="px-2 pb-3">
        <Table>
          <THead>
            <TR>
              <TH>{t("sens.sensor")}</TH>
              <TH>{t("sens.scale")}</TH>
              <TH className="hidden sm:table-cell">{t("sens.module_input")}</TH>
              <TH className="hidden md:table-cell">{t("sens.zones")}</TH>
            </TR>
          </THead>
          <TBody>
            {cfg.sensors!.map((s) => {
              const k = scaleOf(s.type), unit = s.type === "pressure" ? "bar" : sensorUnit(s, types);
              const end = (v: number | undefined) => number((v ?? 0) / k.per, lang, 6);
              return (
                <TR key={s.id} className={cn(s.enabled === false && "text-muted-foreground")}>
                  <TD>
                    <span className="flex flex-wrap items-center gap-x-2">
                      <span className="font-semibold [overflow-wrap:anywhere]">{s.name}</span>
                      {s.enabled === false && <Badge variant="muted">{t("cfg.off")}</Badge>}
                    </span>
                    <div className="text-xs text-muted-foreground">{tr("sens.type", s.type)}</div>
                  </TD>
                  <TD className="whitespace-nowrap tabular-nums">{t("sens.scale_value", { a: end(s[k.v4]), b: end(s[k.v20]), u: unit })}</TD>
                  <TD className="hidden tabular-nums sm:table-cell">{`${s.module} / ${s.channel}`}</TD>
                  <TD className="hidden md:table-cell">{(s.zones ?? []).map(zone).join(", ") || "—"}</TD>
                </TR>
              );
            })}
          </TBody>
        </Table>
      </CardContent>
    </Card>
  );
}

function Adjustments({ cfg }: { cfg: ControllerConfig }) {
  const { t, lang } = useT();
  const month = controllerMonth(cfg);
  const monthly = cfg.adjust_monthly;
  const top = Math.max(100, ...(monthly?.pct ?? []));
  return (
    <Card>
      <CardHeader>
        <CardTitle className="text-base">{t("cfg.adjust_title")}</CardTitle>
      </CardHeader>
      <CardContent className="grid gap-3 text-sm">
        <div className="flex items-baseline justify-between gap-2">
          <span>{t("cfg.adjust_global")}</span>
          <span className="font-bold tabular-nums">{cfg.adjust_pct}%</span>
        </div>
        {monthly && (
          <div className="grid gap-2 border-t pt-3">
            <div className="flex items-center justify-between gap-2">
              <span>{t("cfg.adjust_monthly")}</span>
              <Badge variant={monthly.enabled ? "success" : "muted"}>{t(monthly.enabled ? "cfg.adjust_on" : "cfg.adjust_off")}</Badge>
            </div>
            {monthly.enabled && (
              <ul className="grid gap-1">
                {monthly.pct.map((v, i) => {
                  const current = i + 1 === month;
                  return (
                    <li key={i} aria-current={current ? "date" : undefined} className={cn("grid grid-cols-[2.25rem_1fr_2.75rem] items-center gap-2 rounded-md px-1.5 py-0.5 text-xs", current ? "bg-primary/10 font-bold" : "text-muted-foreground")}>
                      <span>{monthName(i + 1, lang)}</span>
                      <span className="h-1.5 rounded-full bg-muted" aria-hidden>
                        <span className={cn("block h-full rounded-full", current ? "bg-primary" : "bg-primary/40")} style={{ width: `${(v / top) * 100}%` }} />
                      </span>
                      <span className="text-right text-foreground tabular-nums">{v}%</span>
                    </li>
                  );
                })}
              </ul>
            )}
          </div>
        )}
        <p className="text-xs text-muted-foreground">{t(monthly ? "cfg.adjust_note" : "cfg.adjust_note_global")}</p>
      </CardContent>
    </Card>
  );
}
