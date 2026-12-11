import { AlertTriangle, CheckCircle2, Info, OctagonAlert } from "lucide-react";
import { cn } from "@/lib/utils";

export function Alert({ kind = "info", children, className }: { kind?: "info" | "warn" | "error" | "success"; children: React.ReactNode; className?: string }) {
  const Icon = kind === "error" ? OctagonAlert : kind === "warn" ? AlertTriangle : kind === "success" ? CheckCircle2 : Info;
  return (
    <div
      role={kind === "info" || kind === "success" ? "note" : "alert"}
      className={cn(
        "flex items-start gap-2.5 rounded-xl border px-3.5 py-2.5 text-sm",
        kind === "error" && "border-destructive/40 bg-destructive/8 [&>svg]:text-destructive",
        kind === "warn" && "border-warning/50 bg-warning/12 [&>svg]:text-warning",
        kind === "info" && "border-info/30 bg-info/8 [&>svg]:text-info",
        kind === "success" && "border-success/30 bg-success/8 [&>svg]:text-success",
        className,
      )}
    >
      <Icon className="mt-0.5 size-4 shrink-0" aria-hidden />
      <div className="min-w-0">{children}</div>
    </div>
  );
}
