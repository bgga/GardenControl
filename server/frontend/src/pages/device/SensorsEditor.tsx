// The `sensors` section in the configuration editor (ADR-057). Modules, their addresses and the bus are set up in the
// controller panel; here a sensor can only use the inputs of the modules listed there. The controller checks everything.
import { Gauge, Plus, Trash2 } from "lucide-react";
import { useState } from "react";
import { number } from "@/lib/format";
import { useT } from "@/lib/i18n";
import { freeInput, LOOP_OPEN_BELOW_UA, previewValue, quantity, scaleOf, sensorUnit, withType, type SensorConfig, type SensorType, type SensorView } from "@/lib/sensors";
import type { ControllerConfig } from "@/lib/types";
import { EmptyState } from "@/components/Kit";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Field, Input, Select } from "@/components/ui/input";
import { Switch } from "@/components/ui/switch";

type Update = (fn: (c: ControllerConfig) => void) => void;

/** Number that may be missing. Keeps the text being typed ("-", "0.") instead of the number it does not make yet. */
function NumberField({ label, value, per = 1, placeholder, onChange }: {
  label: string; value: number | undefined; per?: number; placeholder?: string; onChange: (v: number | undefined) => void;
}) {
  const shown = value === undefined ? "" : String(value / per);
  const [text, setText] = useState<string | null>(null);
  return (
    <Field label={label}>
      <Input
        type="number"
        step="any"
        value={text ?? shown}
        placeholder={placeholder}
        onBlur={() => setText(null)}
        onChange={(e) => {
          setText(e.target.value);
          const n = e.target.valueAsNumber;
          onChange(Number.isNaN(n) ? undefined : per === 1 ? n : Math.round(n * per));
        }}
      />
    </Field>
  );
}

export function SensorsEditor({ cfg, upd, types, max, live, saved }: {
  cfg: ControllerConfig; upd: Update; types: SensorType[]; max: number; live: SensorView[]; saved: SensorConfig[];
}) {
  const { t, tr, lang } = useT();
  const sensors = cfg.sensors ?? [];
  const modules = cfg.rs485?.modules ?? [];
  const free = freeInput(sensors, modules);
  const add = () =>
    upd((c) => {
      const list = (c.sensors ??= []);
      // Above every id in use or just removed, so that a new sensor does not continue the history of another one.
      const used = [...list, ...saved].map((s) => s.id);
      let id = Math.max(0, ...used) + 1;
      if (id > 999) for (id = 1; used.includes(id); ) id++;
      const p = types.find((x) => x.type === "soil_moisture") ?? types[0];
      list.push(withType({ id, name: tr("sens.type", p.type), type: p.type, ...free! }, p));
    });
  return (
    <div className="grid gap-4">
      {sensors.map((s, i) => {
        const set = (fn: (x: SensorConfig) => void) => upd((c) => fn(c.sensors![i]));
        const opt = (key: "decimals" | "filter_s" | "max_age_s" | "alarm_low" | "alarm_high" | "alarm_hysteresis") => (v: number | undefined) =>
          set((x) => {
            if (v === undefined) delete x[key];
            else x[key] = v;
            // The first limit brings a hysteresis of 2 % of the scale: without one the noise would raise it again and again.
            const a = x[k.v4], b = x[k.v20];
            if (v !== undefined && key.startsWith("alarm_") && x.alarm_hysteresis === undefined && a !== undefined && b !== undefined)
              x.alarm_hysteresis = Number((Math.abs(b - a) / k.per / 50).toPrecision(3));
          });
        const k = scaleOf(s.type);
        const scale = (key: typeof k.v4 | typeof k.v20 | typeof k.offset) => (v: number | undefined) =>
          set((x) => {
            if (v === undefined) delete x[key];
            else x[key] = v;
          });
        const profile = types.find((p) => p.type === s.type);
        const u = sensorUnit(s, types) || "…";
        const decimals = s.decimals ?? profile?.decimals ?? 2;
        // The present signal is known only for the input the controller already reads for this sensor.
        const before = saved.find((x) => x.id === s.id);
        const ua = before && before.module === s.module && before.channel === s.channel ? live.find((x) => x.id === s.id)?.current_ua : null;
        const value = ua === null || ua === undefined ? null : previewValue(s, ua);
        const signal = number((ua ?? 0) / 1000, lang, 2);
        const preview = value !== null ? t("sens.preview", { i: signal, v: quantity(value, u, decimals, lang) })
          : ua !== null && ua !== undefined && ua < LOOP_OPEN_BELOW_UA ? t("sens.preview_open", { i: signal }) : null;
        const taken = (n: number) => sensors.some((x) => x !== s && x.module === s.module && x.channel === n);
        return (
          <Card key={s.id}>
            <CardContent className="grid gap-4 pt-4">
              <div className="flex items-center gap-3">
                <Input value={s.name} maxLength={32} onChange={(e) => set((x) => (x.name = e.target.value))} aria-label={`${t("common.name")} · ${t("sens.sensor")} ${s.id}`} />
                <Switch checked={s.enabled ?? true} onChange={(v) => set((x) => (x.enabled = v))} label={`${t("cfg.enabled")} · ${s.name}`} />
                <Button variant="ghost" size="icon" title={t("sens.remove")} aria-label={`${t("sens.remove")} · ${s.name}`} onClick={() => upd((c) => c.sensors!.splice(i, 1))}>
                  <Trash2 />
                </Button>
              </div>
              <div className="grid grid-cols-2 items-end gap-3 lg:grid-cols-4">
                <Field label={t("sens.kind")}>
                  <Select
                    value={s.type}
                    onChange={(e) =>
                      upd((c) => {
                        const p = types.find((x) => x.type === e.target.value)!;
                        const next = withType(s, p);
                        if (s.name === tr("sens.type", s.type)) next.name = tr("sens.type", p.type); // an unchanged name follows the type
                        c.sensors![i] = next;
                      })
                    }
                  >
                    {types.map((p) => (
                      <option key={p.type} value={p.type}>
                        {tr("sens.type", p.type)}
                      </option>
                    ))}
                  </Select>
                </Field>
                <Field label={t("sens.module")}>
                  <Select value={s.module} onChange={(e) => set((x) => (x.module = Number(e.target.value)))}>
                    {!modules.some((m) => m.address === s.module) && <option value={s.module}>{s.module}</option>}
                    {modules.map((m) => (
                      <option key={m.address} value={m.address}>
                        {`${m.address} · ${m.name}`}
                      </option>
                    ))}
                  </Select>
                </Field>
                <Field label={t("sens.input")}>
                  <Select value={s.channel} onChange={(e) => set((x) => (x.channel = Number(e.target.value)))}>
                    {[1, 2, 3, 4, 5, 6, 7, 8].map((n) => (
                      <option key={n} value={n} disabled={taken(n)}>
                        {taken(n) ? `${n} · ${t("sens.taken")}` : n}
                      </option>
                    ))}
                  </Select>
                </Field>
                {profile?.unit === "" && (
                  <Field label={t("sens.unit")}>
                    <Input value={s.unit ?? ""} maxLength={16} onChange={(e) => set((x) => (x.unit = e.target.value))} />
                  </Field>
                )}
                <NumberField label={t("sens.at4", { u })} value={s[k.v4]} per={k.per} onChange={scale(k.v4)} />
                <NumberField label={t("sens.at20", { u })} value={s[k.v20]} per={k.per} onChange={scale(k.v20)} />
                <NumberField label={t("sens.offset", { u })} value={s[k.offset]} per={k.per} onChange={scale(k.offset)} />
              </div>
              {preview && <p className="text-xs text-muted-foreground">{preview}</p>}
              {cfg.zones.length > 0 && (
                <fieldset className="grid gap-2">
                  <legend className="mb-1.5 text-sm font-medium">{t("sens.zones")}</legend>
                  <div className="flex flex-wrap gap-x-4 gap-y-2">
                    {cfg.zones.map((z) => (
                      <label key={z.id} className="flex min-h-10 items-center gap-2 text-sm">
                        <input
                          type="checkbox"
                          className="size-4 accent-primary"
                          checked={(s.zones ?? []).includes(z.id)}
                          onChange={(e) =>
                            set((x) => {
                              const ids = new Set(x.zones ?? []);
                              if (e.target.checked) ids.add(z.id);
                              else ids.delete(z.id);
                              x.zones = [...ids].sort((a, b) => a - b);
                            })
                          }
                        />
                        {z.name || `#${z.id}`}
                      </label>
                    ))}
                  </div>
                </fieldset>
              )}
              <details>
                <summary className="cursor-pointer text-sm font-semibold">{t("sens.more")}</summary>
                <div className="mt-3 grid grid-cols-2 items-end gap-3 lg:grid-cols-3">
                  <NumberField label={t("sens.alarm_low", { u })} value={s.alarm_low} onChange={opt("alarm_low")} />
                  <NumberField label={t("sens.alarm_high", { u })} value={s.alarm_high} onChange={opt("alarm_high")} />
                  <NumberField label={t("sens.hysteresis", { u })} value={s.alarm_hysteresis} onChange={opt("alarm_hysteresis")} />
                  <NumberField label={t("sens.filter")} value={s.filter_s} placeholder="0" onChange={opt("filter_s")} />
                  <NumberField label={t("sens.max_age")} value={s.max_age_s} placeholder="15" onChange={opt("max_age_s")} />
                  <NumberField label={t("sens.decimals")} value={s.decimals} placeholder={String(profile?.decimals ?? 2)} onChange={opt("decimals")} />
                </div>
                <p className="mt-2 text-xs text-muted-foreground">{t("sens.more_note")}</p>
              </details>
            </CardContent>
          </Card>
        );
      })}
      {sensors.length === 0 && <EmptyState icon={Gauge} title={t("common.none")} hint={modules.length ? undefined : t("sens.need_module")} />}
      <div>
        <Button variant="outline" onClick={add} disabled={!free || sensors.length >= max || types.length === 0}>
          <Plus /> {t("sens.add")}
        </Button>
        {sensors.length >= max && <p className="mt-2 text-xs text-muted-foreground">{t("sens.max_reached", { n: max })}</p>}
      </div>
    </div>
  );
}
