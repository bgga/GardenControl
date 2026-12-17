// Small presentational building blocks shared by the pages (design notes: server/frontend/DESIGN.md).
import type { LucideIcon } from "lucide-react";
import { cn } from "@/lib/utils";
import { Card } from "@/components/ui/card";

export type Tone = "primary" | "water" | "success" | "warning" | "destructive" | "info" | "muted";

const dotColor: Record<Tone, string> = {
  primary: "bg-primary", water: "bg-water", success: "bg-success", warning: "bg-warning",
  destructive: "bg-destructive", info: "bg-info", muted: "bg-muted-foreground/60",
};
const tileColor: Record<Tone, string> = {
  primary: "bg-primary/10 text-primary", water: "bg-water/12 text-water", success: "bg-success/12 text-success",
  warning: "bg-warning/18 text-warning", destructive: "bg-destructive/10 text-destructive", info: "bg-info/12 text-info",
  muted: "bg-muted text-muted-foreground",
};

/** Status dot; `live` adds an expanding ring (disabled by prefers-reduced-motion). Decorative: pair it with text. */
export function StatusDot({ tone, live, className }: { tone: Tone; live?: boolean; className?: string }) {
  return (
    <span className={cn("relative inline-flex size-2.5 shrink-0", className)} aria-hidden>
      {live && <span className={cn("absolute inset-0 rounded-full animate-ring", dotColor[tone])} />}
      <span className={cn("relative inline-flex size-2.5 rounded-full", dotColor[tone])} />
    </span>
  );
}

export function IconTile({ icon: Icon, tone = "primary", className }: { icon: LucideIcon; tone?: Tone; className?: string }) {
  return (
    <span className={cn("inline-flex size-10 shrink-0 items-center justify-center rounded-xl", tileColor[tone], className)} aria-hidden>
      <Icon className="size-5" />
    </span>
  );
}

export function PageHeader({ title, description, actions, children }: {
  title: React.ReactNode; description?: React.ReactNode; actions?: React.ReactNode; children?: React.ReactNode;
}) {
  return (
    <div className="flex flex-wrap items-end gap-x-4 gap-y-3">
      <div className="min-w-[min(100%,22rem)] flex-1">
        <h1 className="flex flex-wrap items-center gap-x-3 gap-y-1.5 text-2xl font-bold break-words md:text-[1.75rem]">{title}</h1>
        {description && <p className="mt-1 max-w-3xl text-sm text-muted-foreground">{description}</p>}
        {children}
      </div>
      {actions && <div className="flex w-full flex-wrap items-center gap-2 sm:w-auto [&>button]:flex-1 sm:[&>button]:flex-none">{actions}</div>}
    </div>
  );
}

export function StatCard({ icon, tone = "primary", label, value, sub, wrapSub, className }: {
  icon: LucideIcon; tone?: Tone; label: string; value: React.ReactNode; sub?: React.ReactNode; wrapSub?: boolean; className?: string;
}) {
  return (
    <Card className={cn("flex items-center gap-3 p-3.5 sm:gap-3.5 sm:p-4", className)}>
      <IconTile icon={icon} tone={tone} />
      <div className="min-w-0">
        <div className="text-xs font-medium leading-tight text-muted-foreground">{label}</div>
        <div className="truncate text-xl font-bold tabular-nums leading-tight">{value}</div>
        {sub && <div className={cn("text-xs text-muted-foreground", wrapSub ? "leading-snug" : "truncate")}>{sub}</div>}
      </div>
    </Card>
  );
}

export function EmptyState({ icon: Icon, title, hint, action, className }: {
  icon: LucideIcon; title: string; hint?: string; action?: React.ReactNode; className?: string;
}) {
  return (
    <div className={cn("flex flex-col items-center justify-center gap-2 py-6 text-center", className)}>
      <span className="inline-flex size-11 items-center justify-center rounded-full bg-muted text-muted-foreground" aria-hidden>
        <Icon className="size-5" />
      </span>
      <div className="text-sm font-medium">{title}</div>
      {hint && <div className="max-w-xs text-xs text-muted-foreground">{hint}</div>}
      {action}
    </div>
  );
}

/** Determinate progress (0..1). */
export function Progress({ value, tone = "water", label }: { value: number; tone?: Tone; label: string }) {
  const pct = Math.round(Math.min(1, Math.max(0, value)) * 100);
  return (
    <div className="h-2 w-full overflow-hidden rounded-full bg-muted" role="progressbar" aria-label={label} aria-valuenow={pct} aria-valuemin={0} aria-valuemax={100}>
      <div className={cn("h-full rounded-full transition-[width] duration-700 ease-linear", dotColor[tone])} style={{ width: `${pct}%` }} />
    </div>
  );
}
