import { Check, Map as MapIcon, Pencil, Undo2, Upload } from "lucide-react";
import { useEffect, useMemo, useRef, useState } from "react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import type { Point } from "@/lib/geometry";
import { useApi, useTick } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { store, useStore } from "@/lib/store";
import { EmptyState, PageHeader } from "@/components/Kit";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Select } from "@/components/ui/input";
import { Tabs } from "@/components/ui/tabs";
import type { ZoneMeta } from "@/pages/device/config";
import { Plan, type ColorBy } from "./Plan";
import { ZoneDetails, ZoneList } from "./ZoneInfo";
import { AGE_STEPS, zoneKey, type MapZone } from "./zones";

interface MapMeta { has_image: boolean; updated_at: number | null; zones: MapZone[] }

/** Garden plan with information about every zone. It never sends commands: watering is started on the controller page. */
export function MapPage() {
  const { t, lang } = useT();
  useTick();
  const isAdmin = useStore((s) => s.user)?.role === "admin";
  const devices = useStore((s) => s.devices);
  const tick = useStore((s) => s.eventTick);
  // History changes with events, planned starts with the controller's program state and configuration.
  const starts = [...devices.values()].map((d) => `${d.config.reported_revision}:${d.programs.map((p) => p.next_run).join()}`).join("|");
  const m = useApi<MapMeta>("map", [tick, starts]);
  const imgUrl = usePlanImage(m.data);
  const [selected, setSelected] = useState<string | null>(null);
  const [hover, setHover] = useState<string | null>(null);
  const [colorBy, setColorBy] = useState<ColorBy>("zones");
  const [edit, setEdit] = useState(false);
  const [drawing, setDrawing] = useState("");
  const [points, setPoints] = useState<Point[]>([]);
  const fileRef = useRef<HTMLInputElement>(null);
  const zones = useMemo(() => m.data?.zones ?? [], [m.data]);
  if (!m.data) return <p className="text-sm text-muted-foreground">{t("common.loading")}</p>;
  const current = zones.find((z) => zoneKey(z) === selected);
  const draw = (key: string) => {
    setDrawing(key);
    setPoints([]);
  };
  const upload = async (f: File) => {
    try {
      await api.upload("PUT", "map/image", f, f.type);
      m.reload();
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const savePoints = async (pts: Point[] | null) => {
    const z = zones.find((x) => zoneKey(x) === drawing);
    if (!z) return;
    try {
      // Fresh values: flow, area or colour may have been changed in another window since this page loaded.
      const cfg = await api.get<{ zone_meta: Record<string, ZoneMeta> }>(`devices/${z.device_id}/config`);
      const cur = cfg.zone_meta[String(z.zone_id)];
      await api.put(`devices/${z.device_id}/zones/${z.zone_id}/meta`, { flow_lpm: cur?.flow_lpm ?? null, area_m2: cur?.area_m2 ?? null, color: cur?.color ?? null, map_points: pts });
      draw("");
      m.reload();
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const uploadButton = isAdmin && (
    <Button variant="outline" onClick={() => fileRef.current?.click()}>
      <Upload /> {t("map.upload")}
    </Button>
  );
  return (
    <div className="grid gap-4">
      <input ref={fileRef} type="file" accept="image/png,image/jpeg,image/webp" className="hidden" onChange={(e) => e.target.files?.[0] && upload(e.target.files[0])} />
      <PageHeader
        title={t("map.title")}
        description={t("map.hint")}
        actions={
          isAdmin &&
          m.data.has_image && (
            <Button
              variant="outline"
              aria-pressed={edit}
              onClick={() => {
                setEdit(!edit);
                draw("");
              }}
            >
              {edit ? <Check /> : <Pencil />} {t(edit ? "map.edit_done" : "map.edit")}
            </Button>
          )
        }
      />
      <div className="grid items-start gap-4 lg:grid-cols-[minmax(0,1fr)_21rem]">
        <div className="grid min-w-0 gap-3">
          {edit ? (
            <Card className="border-info/40">
              <CardContent className="grid gap-3 pt-4">
                <div className="flex flex-wrap items-center gap-2">
                  <Select value={drawing} onChange={(e) => draw(e.target.value)} className="w-64" aria-label={t("map.draw")}>
                    <option value="">{t("map.draw")}…</option>
                    {zones.map((z) => (
                      <option key={zoneKey(z)} value={zoneKey(z)}>
                        {z.map_points ? "✓ " : ""}
                        {z.zone_id}. {z.name}
                        {devices.size > 1 ? ` · ${devices.get(z.device_id)?.name ?? z.device_id}` : ""}
                      </option>
                    ))}
                  </Select>
                  {drawing && (
                    <>
                      <Button onClick={() => savePoints(points)} disabled={points.length < 3}>
                        {t("common.save")}
                      </Button>
                      <Button variant="outline" onClick={() => setPoints(points.slice(0, -1))} disabled={!points.length}>
                        <Undo2 /> {t("map.undo")}
                      </Button>
                      {zones.find((z) => zoneKey(z) === drawing)?.map_points && (
                        <Button variant="ghost" onClick={() => savePoints(null)}>
                          {t("map.clear")}
                        </Button>
                      )}
                    </>
                  )}
                  <span className="flex-1" />
                  {uploadButton}
                </div>
                <p className="text-xs text-muted-foreground">{t(drawing ? "map.draw_hint" : "map.edit_hint")}</p>
              </CardContent>
            </Card>
          ) : (
            m.data.has_image && (
              <div className="flex flex-wrap items-center gap-x-4 gap-y-2">
                <Tabs<ColorBy>
                  value={colorBy}
                  onChange={setColorBy}
                  items={[
                    { value: "zones", label: t("map.color.zones") },
                    { value: "age", label: t("map.color.age") },
                  ]}
                />
                {colorBy === "age" && (
                  <ul className="flex flex-wrap gap-x-3 gap-y-1 text-xs text-muted-foreground">
                    {AGE_STEPS.map((s) => (
                      <li key={s.key} className="flex items-center gap-1.5">
                        <span className="size-3 rounded border border-water" style={{ backgroundColor: `color-mix(in oklch, var(--water) ${s.opacity * 100}%, transparent)` }} aria-hidden />
                        {t(`map.age.${s.key}`)}
                      </li>
                    ))}
                  </ul>
                )}
              </div>
            )
          )}
          <Card>
            {m.data.has_image ? (
              <CardContent className="p-2">
                {imgUrl && (
                  <Plan
                    url={imgUrl}
                    zones={zones}
                    devices={devices}
                    colorBy={colorBy}
                    selected={selected}
                    hover={hover}
                    onHover={setHover}
                    onSelect={(key) => setSelected(key === selected ? null : key)}
                    drawing={edit ? drawing : ""}
                    points={points}
                    onPoint={(p) => setPoints([...points, p])}
                  />
                )}
              </CardContent>
            ) : (
              <EmptyState icon={MapIcon} title={t("map.no_image")} action={uploadButton} className="py-12" />
            )}
          </Card>
        </div>
        <div className="grid min-w-0 gap-4">
          {current && <ZoneDetails z={current} d={devices.get(current.device_id)} onClose={() => setSelected(null)} />}
          <ZoneList zones={zones} devices={devices} hasPlan={m.data.has_image} colorBy={colorBy} selected={selected} hover={hover} onHover={setHover} onSelect={(key) => setSelected(key === selected ? null : key)} />
        </div>
      </div>
    </div>
  );
}

function usePlanImage(meta: MapMeta | null): string | null {
  const [url, setUrl] = useState<string | null>(null);
  useEffect(() => {
    if (!meta?.has_image) return;
    let made = "", gone = false;
    fetch("/api/map/image", { credentials: "same-origin" })
      .then((r) => (r.ok ? r.blob() : Promise.reject(new Error(String(r.status)))))
      .then((b) => {
        if (gone) return;
        made = URL.createObjectURL(b);
        setUrl(made);
      })
      .catch(() => {});
    return () => {
      gone = true;
      if (made) URL.revokeObjectURL(made);
    };
  }, [meta?.has_image, meta?.updated_at]);
  return url;
}
