import { Upload } from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { store, useStore } from "@/lib/store";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Select } from "@/components/ui/input";

interface MapZone { device_id: string; zone_id: number; name: string; color: string | null; map_points: number[][] | null }
interface MapMeta { has_image: boolean; updated_at: number | null; zones: MapZone[] }

export function MapPage() {
  const { t, lang } = useT();
  const user = useStore((s) => s.user);
  const devices = useStore((s) => s.devices);
  const m = useApi<MapMeta>("map");
  const [imgUrl, setImgUrl] = useState<string | null>(null);
  const [editing, setEditing] = useState<string>("");
  const [points, setPoints] = useState<number[][]>([]);
  const fileRef = useRef<HTMLInputElement>(null);
  const isAdmin = user?.role === "admin";
  useEffect(() => {
    if (!m.data?.has_image) return;
    let url = "";
    fetch("/api/map/image", { credentials: "same-origin" })
      .then((r) => r.blob())
      .then((b) => {
        url = URL.createObjectURL(b);
        setImgUrl(url);
      })
      .catch(() => {});
    return () => {
      if (url) URL.revokeObjectURL(url);
    };
  }, [m.data?.has_image, m.data?.updated_at]);
  const upload = async (f: File) => {
    try {
      await api.upload("PUT", "map/image", f, f.type);
      m.reload();
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const zoneOf = (key: string) => m.data?.zones.find((z) => `${z.device_id}:${z.zone_id}` === key);
  const savePoints = async (pts: number[][] | null) => {
    const z = zoneOf(editing);
    if (!z) return;
    try {
      const cfg = await api.get<{ zone_meta: Record<string, { flow_lpm: number | null; area_m2: number | null; color: string | null }> }>(`devices/${z.device_id}/config`);
      const cur = cfg.zone_meta[String(z.zone_id)] ?? { flow_lpm: null, area_m2: null, color: null };
      await api.put(`devices/${z.device_id}/zones/${z.zone_id}/meta`, { ...cur, map_points: pts });
      setEditing("");
      setPoints([]);
      m.reload();
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const activeKey = (z: MapZone) => {
    const d = devices.get(z.device_id);
    return d?.state?.phase === "watering" && d.state.zone_id === z.zone_id;
  };
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-2">
        <h1 className="flex-1 text-2xl font-bold md:text-[1.75rem]">{t("map.title")}</h1>
        {isAdmin && (
          <>
            <input ref={fileRef} type="file" accept="image/png,image/jpeg,image/webp" className="hidden" onChange={(e) => e.target.files?.[0] && upload(e.target.files[0])} />
            <Button variant="outline" onClick={() => fileRef.current?.click()}>
              <Upload /> {t("map.upload")}
            </Button>
          </>
        )}
      </div>
      {!m.data?.has_image && <Alert>{t("map.no_image")}</Alert>}
      {isAdmin && m.data?.has_image && (
        <div className="flex flex-wrap items-center gap-2">
          <Select value={editing} onChange={(e) => { setEditing(e.target.value); setPoints([]); }} className="w-64" aria-label={t("map.draw")}>
            <option value="">{t("map.draw")}…</option>
            {m.data.zones.map((z) => (
              <option key={`${z.device_id}:${z.zone_id}`} value={`${z.device_id}:${z.zone_id}`}>
                {devices.get(z.device_id)?.name ?? z.device_id} · #{z.zone_id} {z.name}
              </option>
            ))}
          </Select>
          {editing && (
            <>
              <Button onClick={() => savePoints(points.length >= 3 ? points : null)} disabled={points.length > 0 && points.length < 3}>
                {t("common.save")}
              </Button>
              <Button variant="outline" onClick={() => savePoints(null)}>
                {t("map.clear")}
              </Button>
              <span className="text-xs text-muted-foreground">{t("map.draw_hint")}</span>
            </>
          )}
        </div>
      )}
      {imgUrl && (
        <Card>
          <CardContent className="p-2">
            <div className="relative w-full">
              <img src={imgUrl} alt={t("map.title")} className="block w-full rounded-md" />
              <svg
                viewBox="0 0 1000 1000"
                preserveAspectRatio="none"
                className={`absolute inset-0 size-full ${editing ? "cursor-crosshair" : ""}`}
                onClick={(e) => {
                  if (!editing) return;
                  const r = (e.currentTarget as SVGElement).getBoundingClientRect();
                  setPoints([...points, [Math.round(((e.clientX - r.left) / r.width) * 1000) / 1000, Math.round(((e.clientY - r.top) / r.height) * 1000) / 1000]]);
                }}
              >
                {m.data?.zones.filter((z) => z.map_points && `${z.device_id}:${z.zone_id}` !== editing).map((z) => {
                  const on = activeKey(z);
                  const pts = z.map_points!.map(([x, y]) => `${x * 1000},${y * 1000}`).join(" ");
                  const cx = (z.map_points!.reduce((a, p) => a + p[0], 0) / z.map_points!.length) * 1000;
                  const cy = (z.map_points!.reduce((a, p) => a + p[1], 0) / z.map_points!.length) * 1000;
                  return (
                    <g key={`${z.device_id}:${z.zone_id}`}>
                      <polygon points={pts} fill={z.color ?? "#16a34a"} fillOpacity={on ? 0.6 : 0.25} stroke={z.color ?? "#16a34a"} strokeWidth={on ? 6 : 3} className={on ? "animate-pulse" : ""} />
                      <text x={cx} y={cy} textAnchor="middle" fontSize="28" fill="white" stroke="black" strokeWidth="0.8" paintOrder="stroke">
                        {z.name}
                      </text>
                    </g>
                  );
                })}
                {points.length > 0 && <polyline points={points.map(([x, y]) => `${x * 1000},${y * 1000}`).join(" ")} fill="rgba(59,130,246,0.25)" stroke="#3b82f6" strokeWidth={4} />}
              </svg>
            </div>
          </CardContent>
        </Card>
      )}
    </div>
  );
}
