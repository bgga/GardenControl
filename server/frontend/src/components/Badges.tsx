import { Badge, type BadgeVariant } from "@/components/ui/badge";
import { useT } from "@/lib/i18n";
import type { Device, LinkStatus } from "@/lib/types";

const linkVariant: Record<LinkStatus, BadgeVariant> = { online: "success", degraded: "warning", offline: "destructive", unknown: "muted" };

export function LinkBadge({ d }: { d: Device }) {
  const { t, tr } = useT();
  const s = d.link.status;
  return (
    <Badge variant={linkVariant[s]} title={`${t("link.mqtt")}: ${tr("chan", d.link.mqtt)} · ${t("link.rest")}: ${tr("chan", d.link.rest)}`}>
      <span className={`size-1.5 rounded-full ${s === "online" ? "bg-success" : s === "degraded" ? "bg-warning" : s === "offline" ? "bg-destructive-foreground" : "bg-muted-foreground"}`} />
      {tr("link", s)}
    </Badge>
  );
}

export function ModeBadge({ mode }: { mode?: string }) {
  const { tr } = useT();
  const v: BadgeVariant = mode === "fault" ? "destructive" : mode === "auto" ? "success" : mode === "disarmed" ? "muted" : "info";
  return <Badge variant={v}>{tr("mode", mode)}</Badge>;
}

export function OutputBadge({ state }: { state?: string }) {
  const { tr } = useT();
  if (!state) return null;
  // UNKNOWN is never shown as OFF (docs/SAFETY.md).
  const v: BadgeVariant = state === "on" ? "success" : state === "unknown" ? "destructive" : "muted";
  return <Badge variant={v}>{tr("output", state)}</Badge>;
}

export function SimBadge({ d }: { d: Device }) {
  const { t } = useT();
  return d.simulated ? <Badge variant="warning">{t("common.simulator")}</Badge> : null;
}
