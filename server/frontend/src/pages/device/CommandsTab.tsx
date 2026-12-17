import { CheckCheck, Octagon, Play, Send, ShieldCheck, ShieldOff, Square, Timer, type LucideIcon } from "lucide-react";
import { commandLabel, commandReason } from "@/lib/commands";
import { dayText } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { useStore } from "@/lib/store";
import type { Device } from "@/lib/types";
import { EmptyState, IconTile, type Tone } from "@/components/Kit";
import { Badge, type BadgeVariant } from "@/components/ui/badge";
import { Card, CardContent } from "@/components/ui/card";
import { useProgramNames } from "./config";

interface CommandRow {
  request_id: string; command: string; args: { object_id?: number; duration_s?: number; mode?: string };
  channel: string; status: string; result: string; created_at: number; username: string | null;
}

const ICONS: Record<string, LucideIcon> = {
  stop: Octagon, arm: ShieldCheck, disarm: ShieldOff, ack: CheckCheck, ack_all: CheckCheck, zone_start: Play, program_start: Play,
  zone_stop: Square, program_stop: Square, zone_duration: Timer,
};
const statusVariant = (s: string): BadgeVariant =>
  s === "ok" ? "success" : s === "duplicate" || s === "created" ? "muted" : s === "unconfirmed" || s === "device_timeout" ? "warning" : "destructive";
const tone = (c: CommandRow): Tone => (c.command === "stop" ? "destructive" : c.command.endsWith("_start") ? "water" : c.command === "arm" ? "primary" : "muted");

export function CommandsTab({ d }: { d: Device }) {
  const { t, tr, lang } = useT();
  const last = useStore((s) => s.lastCommand);
  const programs = useProgramNames(d.device_id, d.config.reported_revision);
  const c = useApi<{ commands: CommandRow[] }>(`commands?device_id=${d.device_id}&limit=100`, [last?.request_id]);
  if (!c.data) return <p className="text-sm text-muted-foreground">{t("common.loading")}</p>;
  const zones = Object.fromEntries(d.zones.map((z) => [z.id, z.name ?? ""]));
  const byDay: { day: string; rows: CommandRow[] }[] = [];
  for (const x of c.data.commands) {
    const day = dayText(new Date(x.created_at * 1000), lang);
    if (byDay[byDay.length - 1]?.day !== day) byDay.push({ day, rows: [] });
    byDay[byDay.length - 1].rows.push(x);
  }
  if (!byDay.length) return <Card><EmptyState icon={Send} title={t("cmd.none")} hint={t("cmd.hint")} /></Card>;
  const clock = (utc: number) => new Date(utc * 1000).toLocaleTimeString(lang === "pl" ? "pl-PL" : "en-GB");
  return (
    <div className="grid gap-5">
      <p className="text-sm text-muted-foreground">{t("cmd.hint")}</p>
      {byDay.map(({ day, rows }) => (
        <section key={day} className="grid gap-2">
          <h2 className="text-sm font-semibold first-letter:uppercase">{day}</h2>
          <Card>
            <CardContent className="py-1">
              <ul>
                {rows.map((x) => {
                  const reason = commandReason(lang, x.status, x.result);
                  return (
                    <li key={x.request_id} className="flex flex-wrap items-center gap-x-3 gap-y-1 border-b py-2.5 last:border-0 sm:flex-nowrap">
                      <IconTile icon={ICONS[x.command] ?? Send} tone={tone(x)} className="size-9 rounded-lg" />
                      <div className="min-w-0 flex-1">
                        <div className="text-sm font-semibold break-words">{commandLabel(lang, x.command, x.args, { zones, programs })}</div>
                        <div className="text-xs text-muted-foreground">
                          <span className="tabular-nums">{clock(x.created_at)}</span> · {x.username ?? t("cmd.no_user")}
                          {x.channel && ` · ${x.channel.split("+").map((ch) => ch.toUpperCase()).join(" + ")}`}
                        </div>
                      </div>
                      <div className="flex w-full flex-wrap items-center gap-x-2 gap-y-1 pl-12 sm:w-auto sm:max-w-[50%] sm:flex-col sm:items-end sm:pl-0">
                        <Badge variant={statusVariant(x.status)}>{tr("cmd.status", x.status)}</Badge>
                        {reason && <div className="text-xs text-muted-foreground sm:text-right" title={x.result}>{reason}</div>}
                      </div>
                    </li>
                  );
                })}
              </ul>
            </CardContent>
          </Card>
        </section>
      ))}
    </div>
  );
}
