import { ChevronDown, Plus, Trash2 } from "lucide-react";
import { useState } from "react";
import { durationText } from "@/lib/format";
import { useT } from "@/lib/i18n";
import { dayRuleText, daysInMonth, monthDay, monthName } from "@/lib/schedule";
import type { SensorConfig, SensorType, SensorView } from "@/lib/sensors";
import type { ControllerConfig, DayRule, Program } from "@/lib/types";
import { cn } from "@/lib/utils";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Field, Input, Select, UnitInput } from "@/components/ui/input";
import { Switch } from "@/components/ui/switch";
import { Tabs } from "@/components/ui/tabs";
import { WEEKDAYS } from "./config";
import { SensorsEditor } from "./SensorsEditor";

type Update = (fn: (c: ControllerConfig) => void) => void;
type Part = "programs" | "zones" | "adjust" | "sensors";
export interface SensorContext { types: SensorType[]; max: number; live: SensorView[]; saved: SensorConfig[] }

export function ConfigEditor({ cfg, sensors, onChange, onSave, onCancel }: {
  cfg: ControllerConfig; sensors: SensorContext; onChange: (c: ControllerConfig) => void; onSave: () => void; onCancel: () => void;
}) {
  const { t } = useT();
  const [part, setPart] = useState<Part>("programs");
  const upd: Update = (fn) => {
    const n = structuredClone(cfg);
    fn(n);
    onChange(n);
  };
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-x-4 gap-y-2">
        <h2 className="text-lg font-semibold">{t("cfg.edit_title")}</h2>
        <Tabs<Part>
          value={part}
          onChange={setPart}
          items={[
            { value: "programs", label: t("dev.programs") },
            { value: "zones", label: t("dev.zones") },
            { value: "adjust", label: t("cfg.adjust_title") },
            // Older firmware accepts changes of this section only in its own panel.
            ...((cfg.sensor_schema ?? 0) >= 2 ? [{ value: "sensors" as const, label: t("dev.tab.sensors") }] : []),
          ]}
        />
      </div>
      {part === "programs" && <ProgramsEditor cfg={cfg} upd={upd} />}
      {part === "zones" && <ZonesEditor cfg={cfg} upd={upd} />}
      {part === "adjust" && <AdjustEditor cfg={cfg} upd={upd} />}
      {part === "sensors" && <SensorsEditor cfg={cfg} upd={upd} {...sensors} />}
      <div className="sticky bottom-20 z-10 flex flex-wrap items-center justify-end gap-x-4 gap-y-2 rounded-2xl border bg-card/95 p-3 shadow-md backdrop-blur md:bottom-4">
        <p className="min-w-48 flex-1 text-xs text-muted-foreground">{t("cfg.save_note")}</p>
        <div className="flex gap-2">
          <Button variant="outline" onClick={onCancel}>
            {t("common.cancel")}
          </Button>
          <Button onClick={onSave}>{t("cfg.save_draft")}</Button>
        </div>
      </div>
    </div>
  );
}

const MobileLabel = ({ children }: { children: React.ReactNode }) => (
  <span className="mb-1 block text-xs text-muted-foreground lg:hidden" aria-hidden>
    {children}
  </span>
);

function ZonesEditor({ cfg, upd }: { cfg: ControllerConfig; upd: Update }) {
  const { t } = useT();
  const maxStep = cfg.limits?.zone_max_s ?? 1800;
  const anyAdjust = cfg.zones.some((z) => z.adjust_pct !== undefined);
  const cols = anyAdjust ? "lg:grid-cols-[2rem_minmax(8rem,1fr)_8rem_8rem_7rem_3rem]" : "lg:grid-cols-[2rem_minmax(8rem,1fr)_8rem_8rem_3rem]";
  return (
    <Card>
      <CardContent className="pt-4">
        <div className={cn("hidden gap-3 border-b pb-2 text-xs font-semibold text-muted-foreground lg:grid", cols)} aria-hidden>
          <span>#</span>
          <span>{t("common.name")}</span>
          <span>{t("cfg.default_time")}</span>
          <span>{t("cfg.max_time")}</span>
          {anyAdjust && <span>{t("cfg.zone_adjust_short")}</span>}
          <span>{t("common.status")}</span>
        </div>
        {cfg.zones.map((z, i) => {
          const timeField = (key: "default_s" | "max_s", label: string, max?: number) => (
            <div>
              <MobileLabel>{label}</MobileLabel>
              <UnitInput unit="s" min={1} max={max} value={z[key]} onChange={(e) => upd((c) => (c.zones[i][key] = Number(e.target.value)))} aria-label={`${label} [s] · ${z.name}`} />
              <span className="mt-0.5 block pl-3 text-xs text-muted-foreground">{durationText(z[key])}</span>
            </div>
          );
          return (
            <div key={z.id} className={cn("grid grid-cols-3 items-start gap-x-3 gap-y-2 border-b py-3 last:border-0", cols)}>
              <span className="hidden pt-2.5 text-sm text-muted-foreground tabular-nums lg:block" title={`${z.output.driver}:${z.output.channel}`}>
                {z.id}
              </span>
              <div className="col-span-3 flex items-center gap-3 lg:contents">
                <span className="text-sm text-muted-foreground tabular-nums lg:hidden">{z.id}</span>
                <Input value={z.name} maxLength={32} onChange={(e) => upd((c) => (c.zones[i].name = e.target.value))} aria-label={`${t("common.name")} · ${t("common.zone")} ${z.id}`} />
                <span className="flex h-10 items-center lg:order-last">
                  <Switch checked={z.enabled} onChange={(v) => upd((c) => (c.zones[i].enabled = v))} label={`${t("cfg.enabled")} · ${z.name}`} />
                </span>
              </div>
              {timeField("default_s", t("cfg.default_time"))}
              {timeField("max_s", t("cfg.max_time"), maxStep)}
              {anyAdjust && (
                <div>
                  <MobileLabel>{t("cfg.zone_adjust_short")}</MobileLabel>
                  <UnitInput unit="%" min={0} max={200} value={z.adjust_pct ?? 100} onChange={(e) => upd((c) => (c.zones[i].adjust_pct = Number(e.target.value)))} aria-label={`${t("cfg.zone_adjust")} · ${z.name}`} />
                </div>
              )}
            </div>
          );
        })}
      </CardContent>
    </Card>
  );
}

function AdjustEditor({ cfg, upd }: { cfg: ControllerConfig; upd: Update }) {
  const { t, lang } = useT();
  return (
    <Card>
      <CardContent className="grid gap-5 pt-4">
        <Field label={t("cfg.adjust_global")}>
          <UnitInput unit="%" min={0} max={200} value={cfg.adjust_pct} onChange={(e) => upd((c) => (c.adjust_pct = Number(e.target.value)))} wrapperClassName="w-32" />
        </Field>
        {cfg.adjust_monthly && (
          <div className="grid gap-3 border-t pt-4">
            <label className="flex w-fit items-center gap-2 text-sm font-medium">
              <Switch checked={cfg.adjust_monthly.enabled} onChange={(v) => upd((c) => (c.adjust_monthly!.enabled = v))} label={t("cfg.adjust_monthly")} />
              {t("cfg.adjust_monthly")}
            </label>
            {cfg.adjust_monthly.enabled && (
              <div className="grid grid-cols-3 gap-3 sm:grid-cols-4 lg:grid-cols-6">
                {cfg.adjust_monthly.pct.map((v, i) => (
                  <Field key={i} label={monthName(i + 1, lang)}>
                    <UnitInput unit="%" min={0} max={200} value={v} onChange={(e) => upd((c) => (c.adjust_monthly!.pct[i] = Number(e.target.value)))} />
                  </Field>
                ))}
              </div>
            )}
          </div>
        )}
        <p className="text-xs text-muted-foreground">{t(cfg.adjust_monthly ? "cfg.adjust_note" : "cfg.adjust_note_global")}</p>
      </CardContent>
    </Card>
  );
}

function ProgramsEditor({ cfg, upd }: { cfg: ControllerConfig; upd: Update }) {
  const { t } = useT();
  const [open, setOpen] = useState<number | null>(cfg.programs.length === 1 ? cfg.programs[0].id : null);
  const add = () => {
    const id = Math.max(0, ...cfg.programs.map((p) => p.id)) + 1;
    upd((c) =>
      c.programs.push({ id, name: `Program ${id}`, enabled: false, weekdays: [1, 3, 5], start_times: ["06:00"], steps: c.zones[0] ? [{ zone_id: c.zones[0].id, duration_s: 300 }] : [] }),
    );
    setOpen(id);
  };
  return (
    <div className="grid gap-3">
      {cfg.programs.map((p, i) => (
        <ProgramEditor
          key={p.id}
          p={p}
          cfg={cfg}
          open={open === p.id}
          onToggle={() => setOpen(open === p.id ? null : p.id)}
          onChange={(fn) => upd((c) => fn(c.programs[i]))}
          onDelete={() => upd((c) => c.programs.splice(i, 1))}
        />
      ))}
      <Button variant="outline" className="w-fit" onClick={add}>
        <Plus /> {t("cfg.add_program")}
      </Button>
    </div>
  );
}

const PartTitle = ({ children }: { children: React.ReactNode }) => <h4 className="text-sm leading-none font-medium">{children}</h4>;

function ProgramEditor({ p, cfg, open, onToggle, onChange, onDelete }: {
  p: Program; cfg: ControllerConfig; open: boolean; onToggle: () => void; onChange: (fn: (p: Program) => void) => void; onDelete: () => void;
}) {
  const { t, lang } = useT();
  const days = WEEKDAYS[lang];
  const maxStep = cfg.limits?.zone_max_s ?? 1800;
  const total = p.steps.reduce((a, s) => a + s.duration_s, 0);
  return (
    <Card>
      <div className="flex items-center gap-3 p-3 pl-4">
        <button type="button" aria-expanded={open} onClick={onToggle} className="flex min-h-10 min-w-0 flex-1 cursor-pointer items-center gap-3 rounded-lg text-left">
          <ChevronDown className={cn("size-4 shrink-0 text-muted-foreground transition-transform", !open && "-rotate-90")} aria-hidden />
          <span className="min-w-0">
            <span className="flex items-center gap-2">
              <span className="truncate font-semibold">{p.name || "—"}</span>
              {!p.enabled && <Badge variant="muted">{t("cfg.off")}</Badge>}
            </span>
            <span className="block truncate text-xs text-muted-foreground">
              {[p.start_times.join(", "), dayRuleText(p, days, lang), durationText(total)].filter(Boolean).join(" · ")}
            </span>
          </span>
        </button>
        <Switch checked={p.enabled} onChange={(v) => onChange((x) => (x.enabled = v))} label={`${t("cfg.enabled")} · ${p.name}`} />
        <Button size="icon" variant="ghost" onClick={onDelete} aria-label={`${t("common.delete")} · ${p.name}`} title={t("common.delete")}>
          <Trash2 />
        </Button>
      </div>
      {open && (
        <div className="grid gap-x-8 gap-y-6 border-t p-4 xl:grid-cols-2">
          <div className="grid content-start gap-5">
            <Field label={t("common.name")}>
              <Input value={p.name} maxLength={32} onChange={(e) => onChange((x) => (x.name = e.target.value))} />
            </Field>
            <div className="grid gap-2">
              <PartTitle>{t("cfg.start_times")}</PartTitle>
              <div className="flex flex-wrap items-center gap-2">
                {p.start_times.map((st, si) => (
                  <span key={si} className="flex items-center">
                    <Input type="time" value={st} onChange={(e) => onChange((x) => (x.start_times[si] = e.target.value))} className="w-28" aria-label={`${t("cfg.start_times")} ${si + 1}`} />
                    <Button size="icon" variant="ghost" onClick={() => onChange((x) => x.start_times.splice(si, 1))} aria-label={`${t("common.delete")} · ${st}`}>
                      <Trash2 />
                    </Button>
                  </span>
                ))}
                <Button variant="outline" onClick={() => onChange((x) => x.start_times.push("06:00"))}>
                  <Plus /> {t("cfg.add_time")}
                </Button>
              </div>
            </div>
            {cfg.adjust_monthly && <DayRuleFields p={p} onChange={onChange} />}
            {(p.day_rule ?? "weekdays") === "weekdays" && (
              <div className="grid gap-2" role="group" aria-label={t("cfg.weekdays")}>
                <PartTitle>{t("cfg.weekdays")}</PartTitle>
                <div className="flex flex-wrap gap-1">
                  {days.map((dn, di) => {
                    const on = p.weekdays.includes(di + 1);
                    return (
                      <button
                        key={dn}
                        type="button"
                        aria-pressed={on}
                        onClick={() => onChange((x) => (x.weekdays = on ? p.weekdays.filter((w) => w !== di + 1) : [...p.weekdays, di + 1].sort()))}
                        className={cn("size-10 cursor-pointer rounded-lg text-xs font-semibold transition-colors", on ? "bg-primary text-primary-foreground" : "bg-muted text-muted-foreground hover:text-foreground")}
                      >
                        {dn}
                      </button>
                    );
                  })}
                </div>
              </div>
            )}
          </div>
          <div className="grid content-start gap-2">
            <div className="flex items-baseline justify-between gap-2">
              <PartTitle>{t("cfg.steps")}</PartTitle>
              <span className="text-xs text-muted-foreground">{t("cfg.total", { t: durationText(total) })}</span>
            </div>
            {p.steps.map((s, si) => (
              <div key={si} className="grid grid-cols-[1.25rem_minmax(0,1fr)_6rem_2.5rem] items-start gap-2 sm:grid-cols-[1.25rem_minmax(0,1fr)_6.5rem_5.5rem_2.5rem]">
                <span className="pt-2.5 text-sm text-muted-foreground tabular-nums">{si + 1}.</span>
                <Select value={s.zone_id} onChange={(e) => onChange((x) => (x.steps[si].zone_id = Number(e.target.value)))} aria-label={`${t("common.zone")} · ${si + 1}`}>
                  {cfg.zones.map((z) => (
                    <option key={z.id} value={z.id}>
                      {z.id}. {z.name}
                    </option>
                  ))}
                </Select>
                <UnitInput unit="s" min={1} max={maxStep} value={s.duration_s} onChange={(e) => onChange((x) => (x.steps[si].duration_s = Number(e.target.value)))} aria-label={`${t("dev.duration_s")} · ${si + 1}`} />
                <span className="hidden pt-3 text-xs whitespace-nowrap text-muted-foreground tabular-nums sm:block">{durationText(s.duration_s)}</span>
                <Button size="icon" variant="ghost" onClick={() => onChange((x) => x.steps.splice(si, 1))} aria-label={`${t("common.delete")} · ${si + 1}`}>
                  <Trash2 />
                </Button>
              </div>
            ))}
            <Button variant="outline" className="w-fit" onClick={() => onChange((x) => x.steps.push({ zone_id: cfg.zones[0]?.id ?? 1, duration_s: 300 }))} disabled={!cfg.zones.length}>
              <Plus /> {t("cfg.add_step")}
            </Button>
          </div>
        </div>
      )}
    </Card>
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
        <Select value={d} onChange={(e) => onChange((x) => (x[key] = monthDay(m, Number(e.target.value))))} className="w-20 px-2" aria-label={`${label}: ${t("cfg.day")}`}>
          {Array.from({ length: daysInMonth(m) }, (_, i) => (
            <option key={i} value={i + 1}>
              {i + 1}
            </option>
          ))}
        </Select>
        <Select value={m} onChange={(e) => onChange((x) => (x[key] = monthDay(Number(e.target.value), d)))} className="w-24 px-2" aria-label={`${label}: ${t("cfg.month")}`}>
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
      <div className="grid gap-2 pt-1">
        <label className="flex w-fit items-center gap-2 text-sm">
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
        {seasonal && (
          <div className="flex flex-wrap items-center gap-x-3 gap-y-2">
            {monthDayInput("season_from")}
            {monthDayInput("season_to")}
          </div>
        )}
      </div>
    </div>
  );
}

