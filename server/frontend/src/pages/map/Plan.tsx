import { useState } from "react";
import { duration } from "@/lib/format";
import { labelPoint, type Point } from "@/lib/geometry";
import { useT } from "@/lib/i18n";
import type { Device } from "@/lib/types";
import { cn } from "@/lib/utils";
import { ageStep, daysSince, DEFAULT_COLOR, liveState, zoneKey, type MapZone } from "./zones";

export type ColorBy = "zones" | "age";

const svgPoints = (pts: Point[]) => pts.map(([x, y]) => `${x * 1000},${y * 1000}`).join(" ");
const at = ([x, y]: Point) => ({ left: `${x * 100}%`, top: `${y * 100}%` });

/** The plan with zone outlines. Pointer only: the zone list next to it offers the same for the keyboard and screen readers. */
export function Plan({ url, zones, devices, colorBy, selected, hover, onHover, onSelect, drawing, points, onPoint }: {
  url: string; zones: MapZone[]; devices: ReadonlyMap<string, Device>; colorBy: ColorBy; selected: string | null; hover: string | null;
  onHover: (key: string | null) => void; onSelect: (key: string) => void; drawing: string; points: Point[]; onPoint: (p: Point) => void;
}) {
  const { t } = useT();
  const [aspect, setAspect] = useState(1);
  const shown = zones.filter((z) => z.map_points && zoneKey(z) !== drawing);
  return (
    <div className="relative w-full overflow-hidden rounded-lg">
      <img src={url} alt={t("map.title")} className="block w-full" onLoad={(e) => setAspect(e.currentTarget.naturalWidth / e.currentTarget.naturalHeight || 1)} />
      <svg
        viewBox="0 0 1000 1000"
        preserveAspectRatio="none"
        className={cn("absolute inset-0 size-full", drawing && "cursor-crosshair")}
        aria-hidden
        onClick={(e) => {
          if (!drawing) return;
          const r = e.currentTarget.getBoundingClientRect();
          const part = (v: number) => Math.round(Math.min(1, Math.max(0, v)) * 1000) / 1000;
          onPoint([part((e.clientX - r.left) / r.width), part((e.clientY - r.top) / r.height)]);
        }}
      >
        {shown.map((z) => {
          const key = zoneKey(z);
          const { state } = liveState(z, devices.get(z.device_id));
          const focus = key === selected || key === hover;
          const age = ageStep(daysSince(z.history?.last_utc));
          const color = state === "watering" || colorBy === "age" ? "var(--water)" : z.color ?? DEFAULT_COLOR;
          const opacity = state === "watering" ? 0.6 : colorBy === "age" ? age.opacity : focus ? 0.5 : 0.3;
          return (
            <polygon
              key={key}
              points={svgPoints(z.map_points!)}
              fill={color}
              fillOpacity={opacity}
              stroke={key === selected ? "var(--foreground)" : color}
              strokeWidth={focus || state === "watering" ? 4 : 2}
              strokeDasharray={state === "disabled" || state === "offline" ? "6 5" : undefined}
              strokeLinejoin="round"
              vectorEffect="non-scaling-stroke"
              className={cn("transition-[fill-opacity] duration-150", drawing ? "pointer-events-none" : "cursor-pointer", state === "watering" && "motion-safe:animate-pulse")}
              onPointerEnter={(e) => e.pointerType === "mouse" && onHover(key)}
              onPointerLeave={() => onHover(null)}
              onClick={() => !drawing && onSelect(key)}
            />
          );
        })}
        {points.length > 0 && (
          <polygon points={svgPoints(points)} fill="var(--info)" fillOpacity={0.25} stroke="var(--info)" strokeWidth={3} strokeLinejoin="round" vectorEffect="non-scaling-stroke" className="pointer-events-none" />
        )}
      </svg>
      {points.map((p, i) => (
        <span key={i} className="pointer-events-none absolute size-3 -translate-1/2 rounded-full border-2 border-info bg-card" style={at(p)} aria-hidden />
      ))}
      {shown.map((z) => {
        const key = zoneKey(z);
        const { state, remaining } = liveState(z, devices.get(z.device_id));
        const focus = key === selected || key === hover;
        return (
          <span
            key={key}
            aria-hidden
            className={cn(
              "pointer-events-none absolute flex -translate-1/2 items-center gap-1.5 rounded-full border bg-card/90 px-2 py-0.5 text-xs font-semibold whitespace-nowrap shadow-sm",
              focus && "z-10 border-foreground",
              state === "watering" && "z-10 border-water bg-water text-water-foreground",
              (state === "disabled" || state === "offline") && "text-muted-foreground",
            )}
            style={at(labelPoint(z.map_points!, aspect))}
          >
            {z.zone_id}
            <span className={cn(!focus && "hidden sm:inline")}>{z.name}</span>
            {state === "watering" && <span className="tabular-nums">{duration(remaining)}</span>}
          </span>
        );
      })}
    </div>
  );
}
