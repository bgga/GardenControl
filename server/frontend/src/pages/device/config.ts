// Configuration of one controller as the server knows it, shared by the tabs of the device page.
import { useMemo } from "react";
import { useApi } from "@/lib/hooks";
import type { SensorType } from "@/lib/sensors";
import type { ControllerConfig } from "@/lib/types";

export interface ZoneMeta { flow_lpm: number | null; area_m2: number | null; color: string | null; map_points: number[][] | null }
export interface Draft {
  base_revision: number; status: string; detail: string; attempts: number; updated_at: number;
  config: ControllerConfig; base_config: ControllerConfig;
}
export interface ConfigResp {
  reported: { revision: number | null; config: ControllerConfig | null; at: number | null };
  inventory: { hard_limits?: Record<string, number>; sensor_types?: SensorType[] | null } | null;
  draft: Draft | null;
  zone_meta: Record<string, ZoneMeta>;
}

export function useProgramNames(id: string, rev: number | null): Record<number, string> {
  const cfg = useApi<ConfigResp>(`devices/${id}/config`, [rev]);
  return useMemo(() => Object.fromEntries((cfg.data?.reported.config?.programs ?? []).map((p) => [p.id, p.name])), [cfg.data]);
}

export const WEEKDAYS = { pl: ["Pn", "Wt", "Śr", "Cz", "Pt", "So", "Nd"], en: ["Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"] };
