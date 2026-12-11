import { AlertTriangle, Info, OctagonAlert } from "lucide-react";
import { cn } from "@/lib/utils";

export function Alert({ kind = "info", children, className }: { kind?: "info" | "warn" | "error"; children: React.ReactNode; className?: string }) {
  const Icon = kind === "error" ? OctagonAlert : kind === "warn" ? AlertTriangle : Info;
  return (
    <div
      role={kind === "info" ? "note" : "alert"}
      className={cn(
        "flex items-start gap-2 rounded-lg border px-3 py-2 text-sm",
        kind === "error" && "border-destructive/50 bg-destructive/10",
        kind === "warn" && "border-warning/60 bg-warning/15",
        kind === "info" && "border-info/40 bg-info/10",
        className,
      )}
    >
      <Icon className="mt-0.5 size-4 shrink-0" />
      <div className="min-w-0">{children}</div>
    </div>
  );
}
