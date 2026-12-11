import { History as HistoryIcon } from "lucide-react";
import { useEffect, useState } from "react";
import { api } from "@/lib/api";
import { dateTime } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { useStore } from "@/lib/store";
import { EmptyState, StatusDot, type Tone } from "@/components/Kit";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Select } from "@/components/ui/input";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";

interface Ev { device_id: string; seq: number; utc: number | null; type: string; origin: string; zone_id: number | null; program_id: number | null; value: number | null; code: string; detail: string }
const TYPES = ["", "zone_started", "zone_stopped", "program_started", "program_finished", "program_skipped", "mode_changed", "stop_all", "alarm_raised", "alarm_cleared", "config_applied", "boot", "command_rejected"];
const PAGE = 100;

/** Category colour of a controller event (paired with its translated name, never colour alone). */
function eventTone(type: string): Tone {
  if (type === "zone_started" || type === "program_started") return "water";
  if (type === "stop_all" || type === "alarm_raised" || type === "config_rejected") return "destructive";
  if (type === "command_rejected" || type === "program_skipped") return "warning";
  if (type === "alarm_cleared" || type === "alarm_acked" || type === "config_applied") return "success";
  if (type === "mode_changed" || type === "input_changed") return "info";
  return "muted";
}

export function HistoryPage() {
  const { t, tr, lang } = useT();
  const devices = useStore((s) => s.devices);
  const tick = useStore((s) => s.eventTick);
  const [dev, setDev] = useState("");
  const [type, setType] = useState("");
  const [rows, setRows] = useState<Ev[]>([]);
  const [more, setMore] = useState(false);
  const gaps = useApi<{ gaps: unknown[] }>(`history/gaps${dev ? `?device_id=${dev}` : ""}`);
  const load = async (offset: number) => {
    const q = new URLSearchParams({ limit: String(PAGE), offset: String(offset) });
    if (dev) q.set("device_id", dev);
    if (type) q.set("type", type);
    const r = await api.get<{ events: Ev[] }>(`events?${q}`);
    setRows((prev) => (offset ? [...prev, ...r.events] : r.events));
    setMore(r.events.length === PAGE);
  };
  useEffect(() => {
    load(0).catch(() => {});
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [dev, type, tick]);
  return (
    <div className="grid gap-4">
      <h1 className="text-2xl font-bold md:text-[1.75rem]">{t("hist.title")}</h1>
      <div className="flex flex-wrap gap-2">
        <Select value={dev} onChange={(e) => setDev(e.target.value)} className="min-w-0 flex-1 sm:w-56 sm:flex-none" aria-label={t("common.device")}>
          <option value="">{t("common.all")}</option>
          {[...devices.values()].filter((d) => d.adopted).map((d) => (
            <option key={d.device_id} value={d.device_id}>
              {d.name}
            </option>
          ))}
        </Select>
        <Select value={type} onChange={(e) => setType(e.target.value)} className="min-w-0 flex-1 sm:w-56 sm:flex-none" aria-label={t("hist.type")}>
          {TYPES.map((x) => (
            <option key={x} value={x}>
              {x ? tr("ev", x) : t("common.all")}
            </option>
          ))}
        </Select>
      </div>
      {!!gaps.data?.gaps.length && <Alert kind="warn">{t("hist.gaps", { n: gaps.data.gaps.length })}</Alert>}
      <Card>
        <CardContent className="pt-3">
          <Table>
            <THead>
              <TR>
                <TH>{t("common.time")}</TH>
                <TH>{t("common.device")}</TH>
                <TH>{t("hist.type")}</TH>
                <TH>{t("hist.origin")}</TH>
                <TH>{t("common.zone")}</TH>
                <TH>{t("hist.value")}</TH>
                <TH>{t("hist.code")}</TH>
              </TR>
            </THead>
            <TBody>
              {rows.map((e) => (
                <TR key={`${e.device_id}-${e.seq}`}>
                  <TD className="whitespace-nowrap">{e.utc ? dateTime(e.utc, lang) : <span className="text-muted-foreground">{t("hist.unknown_time")}</span>}</TD>
                  <TD>{devices.get(e.device_id)?.name ?? e.device_id}</TD>
                  <TD title={e.type}>
                    <span className="inline-flex items-center gap-2 font-medium">
                      <StatusDot tone={eventTone(e.type)} />
                      {tr("ev", e.type)}
                    </span>
                  </TD>
                  <TD className="text-muted-foreground">{tr("origin", e.origin)}</TD>
                  <TD>{e.zone_id || (e.program_id ? `P${e.program_id}` : "")}</TD>
                  <TD>{e.value ?? ""}</TD>
                  <TD className="font-mono text-xs">
                    {e.code}
                    {e.detail && <span className="text-muted-foreground"> {e.detail}</span>}
                  </TD>
                </TR>
              ))}
            </TBody>
          </Table>
          {rows.length === 0 && <EmptyState icon={HistoryIcon} title={t("common.none")} />}
          {more && (
            <Button variant="outline" className="mt-3" onClick={() => load(rows.length)}>
              {t("hist.more")}
            </Button>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
