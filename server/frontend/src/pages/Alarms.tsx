import { ShieldCheck } from "lucide-react";
import { useState } from "react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { dateTime } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT } from "@/lib/i18n";
import { store, useStore } from "@/lib/store";
import type { CommandResult, Notification, ServerAlarm } from "@/lib/types";
import { EmptyState } from "@/components/Kit";
import { LoadError } from "@/components/LoadError";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

export function AlarmsPage() {
  const { t, tr, lang } = useT();
  const devices = useStore((s) => s.devices);
  const user = useStore((s) => s.user);
  const tick = useStore((s) => s.unread);
  const alarmTick = useStore((s) => s.alarmTick);
  const [scope, setScope] = useState<"1" | "0">("1");
  const al = useApi<{ alarms: ServerAlarm[] }>(`alarms?active=${scope}`, [alarmTick]);
  const no = useApi<{ notifications: Notification[]; unread: number }>("notifications?limit=100", [tick]);
  const ack = async (a: ServerAlarm) => {
    try {
      const r = await api.post<CommandResult | { ok: boolean }>(`alarms/${a.id}/ack`);
      if ("status" in r && r.status !== "ok" && r.status !== "duplicate") store.toast("warn", `${r.status}: ${r.result}`);
      al.reload();
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const markRead = async () => {
    try {
      await api.post("notifications/read", { all: true });
      store.setUnread(0);
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    no.reload();
  };
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-2">
        <h1 className="flex-1 text-2xl font-bold md:text-[1.75rem]">{t("al.title")}</h1>
        <Tabs<"1" | "0"> value={scope} onChange={setScope} items={[{ value: "1", label: t("al.active") }, { value: "0", label: t("al.history") }]} />
      </div>
      <Alert>{t("al.ack_note")}</Alert>
      <LoadError q={al} />
      <LoadError q={no} />
      <Card>
        <CardContent className="pt-4">
          <Table>
            <THead>
              <TR>
                <TH>{t("common.time")}</TH>
                <TH>{t("common.device")}</TH>
                <TH>{t("hist.code")}</TH>
                <TH>{t("hist.origin")}</TH>
                <TH>{t("common.status")}</TH>
                <TH />
              </TR>
            </THead>
            <TBody>
              {(al.data?.alarms ?? []).map((a) => (
                <TR key={a.id}>
                  <TD className="whitespace-nowrap">{dateTime(a.raised_at, lang)}</TD>
                  <TD>{devices.get(a.device_id)?.name ?? (a.device_id || "—")}</TD>
                  <TD>
                    <Badge variant={a.severity === "critical" ? "destructive" : a.severity === "warning" ? "warning" : "muted"}>{a.code}</Badge>{" "}
                    <span className="text-xs text-muted-foreground">{a.detail}</span>
                  </TD>
                  <TD>{tr("al.source", a.source)}</TD>
                  <TD>{a.active ? "active" : "cleared"}{a.acked ? " · ack" : ""}</TD>
                  <TD>
                    {!a.acked && user?.role !== "viewer" && (
                      <Button size="sm" variant="outline" onClick={() => ack(a)}>
                        {t("al.ack")}
                      </Button>
                    )}
                  </TD>
                </TR>
              ))}
            </TBody>
          </Table>
          {al.data && al.data.alarms.length === 0 && <EmptyState icon={ShieldCheck} title={t("al.none")} />}
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <div className="flex items-center gap-2">
            <CardTitle className="flex-1 text-base">{t("notif.title")}</CardTitle>
            {!!no.data?.unread && user?.role !== "viewer" && (
              <Button size="sm" variant="outline" onClick={markRead}>
                {t("notif.mark_read")}
              </Button>
            )}
          </div>
        </CardHeader>
        <CardContent className="grid gap-1 text-sm">
          {(no.data?.notifications ?? []).map((n) => (
            <div key={n.id} className={`flex flex-wrap gap-2 ${n.read ? "text-muted-foreground" : ""}`}>
              <span className="whitespace-nowrap">{dateTime(n.created_at, lang)}</span>
              <Badge variant={n.level === "critical" ? "destructive" : n.level === "warning" ? "warning" : "muted"}>{n.level}</Badge>
              <span>{devices.get(n.device_id)?.name ?? n.device_id}</span>
              <span className="font-medium">{n.code}</span>
              <span>{n.detail}</span>
            </div>
          ))}
        </CardContent>
      </Card>
    </div>
  );
}
