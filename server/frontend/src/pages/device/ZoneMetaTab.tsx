import { useState } from "react";
import { Droplets, Save } from "lucide-react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { store } from "@/lib/store";
import type { Device } from "@/lib/types";
import { EmptyState } from "@/components/Kit";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from "@/components/ui/card";
import { Input, UnitInput } from "@/components/ui/input";
import type { ConfigResp } from "./config";

interface Row { flow: string; area: string; color: string }
const DEFAULT_COLOR = "#16a34a"; // the same fallback as on the garden map

export function ZoneMetaTab({ d, isAdmin }: { d: Device; isAdmin: boolean }) {
  const { t, lang } = useT();
  const c = useApi<ConfigResp>(`devices/${d.device_id}/config`);
  const [edits, setEdits] = useState<Record<number, Partial<Row>>>({});
  const [saving, setSaving] = useState(false);
  if (!c.data) return <p className="text-sm text-muted-foreground">{t("common.loading")}</p>;
  const meta = c.data.zone_meta;
  const saved = (id: number): Row => {
    const m = meta[String(id)];
    return { flow: m?.flow_lpm?.toString() ?? "", area: m?.area_m2?.toString() ?? "", color: m?.color ?? DEFAULT_COLOR };
  };
  const row = (id: number): Row => ({ ...saved(id), ...edits[id] });
  const changed = d.zones.filter((z) => (["flow", "area", "color"] as const).some((k) => row(z.id)[k] !== saved(z.id)[k]));
  const withFlow = d.zones.filter((z) => saved(z.id).flow !== "").length;
  const set = (id: number, patch: Partial<Row>) => setEdits({ ...edits, [id]: { ...edits[id], ...patch } });
  const save = async () => {
    setSaving(true);
    const left = { ...edits };
    try {
      for (const z of changed) {
        const v = row(z.id), m = meta[String(z.id)];
        await api.put(`devices/${d.device_id}/zones/${z.id}/meta`, {
          flow_lpm: v.flow === "" ? null : Number(v.flow),
          area_m2: v.area === "" ? null : Number(v.area),
          color: v.color === saved(z.id).color ? (m?.color ?? null) : v.color,
          map_points: m?.map_points ?? null,
        });
        delete left[z.id];
      }
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e)); // zones not saved yet keep their edits
    }
    await c.reload();
    setEdits(left);
    setSaving(false);
  };
  const cols = "grid-cols-[1fr_1fr_3.5rem] sm:grid-cols-[minmax(0,1fr)_9rem_9rem_3.5rem]";
  return (
    <Card>
      <CardHeader>
        <CardTitle className="text-base">{t("zm.title")}</CardTitle>
        <CardDescription>{t("zm.hint")}</CardDescription>
        <CardDescription>{t("zm.summary", { n: withFlow, all: d.zones.length })}</CardDescription>
      </CardHeader>
      <CardContent>
        <div className={`grid gap-3 border-b py-2 text-xs font-semibold text-muted-foreground ${cols}`} aria-hidden>
          <span className="hidden sm:block">{t("common.zone")}</span>
          <span>{t("zm.flow_short")}</span>
          <span>{t("zm.area_short")}</span>
          <span>{t("zm.color")}</span>
        </div>
        {d.zones.map((z) => {
          const v = row(z.id);
          return (
            <div key={z.id} className={`grid items-center gap-x-3 gap-y-1.5 border-b py-2.5 last:border-0 ${cols}`}>
              <div className="col-span-3 flex min-w-0 items-center gap-2 sm:col-span-1">
                <span className="w-4 shrink-0 text-xs text-muted-foreground tabular-nums">{z.id}</span>
                <span className="truncate font-semibold">{z.name || "—"}</span>
              </div>
              <UnitInput unit="l/min" min={0} step="0.1" placeholder="—" value={v.flow} disabled={!isAdmin} onChange={(e) => set(z.id, { flow: e.target.value })} aria-label={`${t("zm.flow")} · ${z.name}`} />
              <UnitInput unit="m²" min={0} step="0.1" placeholder="—" value={v.area} disabled={!isAdmin} onChange={(e) => set(z.id, { area: e.target.value })} aria-label={`${t("zm.area")} · ${z.name}`} />
              <Input type="color" value={v.color} disabled={!isAdmin} onChange={(e) => set(z.id, { color: e.target.value })} aria-label={`${t("zm.color")} · ${z.name}`} />
            </div>
          );
        })}
        {d.zones.length === 0 && <EmptyState icon={Droplets} title={t("common.none")} />}
        {isAdmin && d.zones.length > 0 && (
          <div className="flex flex-wrap items-center justify-end gap-3 pt-4">
            <span className="text-xs text-muted-foreground" role="status">
              {changed.length > 0 && t("zm.unsaved", { n: changed.length })}
            </span>
            {changed.length > 0 && (
              <Button variant="outline" onClick={() => setEdits({})} disabled={saving}>
                {t("common.cancel")}
              </Button>
            )}
            <Button onClick={save} disabled={saving || changed.length === 0}>
              <Save /> {t("common.save")}
            </Button>
          </div>
        )}
      </CardContent>
    </Card>
  );
}
