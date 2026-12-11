import { cn } from "@/lib/utils";

/** Segmented control. Arrow keys move between tabs (WAI-ARIA tabs pattern). */
export function Tabs<T extends string>({ value, onChange, items, className }: {
  value: T; onChange: (v: T) => void; items: { value: T; label: string }[]; className?: string;
}) {
  const move = (dir: number) => {
    const i = items.findIndex((it) => it.value === value);
    onChange(items[(i + dir + items.length) % items.length].value);
  };
  return (
    <div
      role="tablist"
      className={cn("inline-flex max-w-full overflow-x-auto rounded-xl bg-muted p-1 text-muted-foreground", className)}
      onKeyDown={(e) => {
        if (e.key === "ArrowRight") move(1);
        else if (e.key === "ArrowLeft") move(-1);
      }}
    >
      {items.map((it) => (
        <button
          key={it.value}
          role="tab"
          type="button"
          tabIndex={value === it.value ? 0 : -1}
          aria-selected={value === it.value}
          onClick={() => onChange(it.value)}
          className={cn(
            "min-h-9 cursor-pointer rounded-lg px-3.5 py-1.5 text-sm font-semibold whitespace-nowrap transition-colors duration-150",
            value === it.value ? "bg-card text-foreground shadow-sm" : "hover:text-foreground",
          )}
        >
          {it.label}
        </button>
      ))}
    </div>
  );
}
