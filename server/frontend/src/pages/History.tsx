import { History as HistoryIcon } from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { api, ApiError } from "@/lib/api";
import { dateTime } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { useStore } from "@/lib/store";
import { EmptyState, StatusDot, type Tone } from "@/components/Kit";
import { LoadError } from "@/components/LoadError";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent } from "@/components/ui/card";
import { Select } from "@/components/ui/input";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";

interface Ev { device_id: string; epoch: number; seq: number; utc: number | null; type: string; origin: string; zone_id: number | null; program_id: number | null; value: number | null; code: string; detail: string }
const TYPES = ["", "zone_started", "zone_stopped", "program_started", "program_finished", "program_skipped", "mode_changed", "stop_all", "alarm_raised", "alarm_cleared", "config_applied", "boot", "command_rejected"];
const PAGE = 100;
const MAX_PAGE = 500; // the server's limit
const rowKey = (e: Ev) => `${e.device_id}-${e.epoch}-${e.seq}`;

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
  const [error, setError] = useState<ApiError | null>(null);
  const [loading, setLoading] = useState(false);
  const seq = useRef(0);
  const shown = useRef("");
  const load = async (offset: number, limit = PAGE) => {
    const my = ++seq.current; // answers may arrive in another order than the questions
    const q = new URLSearchParams({ limit: String(limit), offset: String(offset) });
    if (dev) q.set("device_id", dev);
    if (type) q.set("type", type);
    setLoading(true);
    try {
      const r = await api.get<{ events: Ev[] }>(`events?${q}`);
      if (my !== seq.current) return;
      shown.current = `${dev}|${type}`;
      setRows((prev) => {
        if (!offset) return r.events;
        const known = new Set(prev.map(rowKey)); // new events move the pages
        return [...prev, ...r.events.filter((e) => !known.has(rowKey(e)))];
      });
      setMore(r.events.length === limit);
      setError(null);
    } catch (e) {
      if (my !== seq.current) return;
      setError(e instanceof ApiError ? e : new ApiError(0, { error: "network" }));
      if (shown.current !== `${dev}|${type}`) setRows([]); // rows of another filter would be a wrong answer
    } finally {
      if (my === seq.current) setLoading(false);
    }
  };
  useEffect(() => {
    // A new event reloads what is shown, including the pages added with "more".
    load(0, shown.current === `${dev}|${type}` ? Math.min(MAX_PAGE, Math.max(PAGE, rows.length)) : PAGE);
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
      <LoadError q={{ data: rows.length ? rows : null, error, loading, reload: () => load(0) }} />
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
                <TR key={rowKey(e)}>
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
          {rows.length === 0 && !error && !loading && <EmptyState icon={HistoryIcon} title={t("common.none")} />}
          {more && (
            <Button variant="outline" className="mt-3" onClick={() => load(rows.length)} disabled={loading}>
              {t("hist.more")}
            </Button>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
