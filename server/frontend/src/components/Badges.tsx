import { Badge, type BadgeVariant } from "@/components/ui/badge";
import { StatusDot, type Tone } from "@/components/Kit";
import { useT } from "@/lib/i18n";
import type { Device, LinkStatus } from "@/lib/types";

const linkVariant: Record<LinkStatus, BadgeVariant> = { online: "success", degraded: "warning", offline: "destructive", unknown: "muted" };
const linkTone: Record<LinkStatus, Tone> = { online: "success", degraded: "warning", offline: "destructive", unknown: "muted" };

export function LinkBadge({ d }: { d: Device }) {
  const { t, tr } = useT();
  const s = d.link.status;
  return (
    <Badge variant={linkVariant[s]} title={`${t("link.mqtt")}: ${tr("chan", d.link.mqtt)} · ${t("link.rest")}: ${tr("chan", d.link.rest)}`}>
      {s === "offline" ? <span className="size-1.5 rounded-full bg-destructive-foreground" aria-hidden /> : <StatusDot tone={linkTone[s]} className="size-1.5 [&>span]:size-1.5" />}
      {tr("link", s)}
    </Badge>
  );
}

export function modeTone(mode?: string): Tone {
  return mode === "fault" ? "destructive" : mode === "auto" ? "success" : mode === "disarmed" ? "muted" : "info";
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
  const v: BadgeVariant = state === "on" ? "water" : state === "unknown" ? "destructive" : "muted";
  return <Badge variant={v}>{tr("output", state)}</Badge>;
}

export function SimBadge({ d }: { d: Device }) {
  const { t } = useT();
  return d.simulated ? <Badge variant="warning">{t("common.simulator")}</Badge> : null;
}
