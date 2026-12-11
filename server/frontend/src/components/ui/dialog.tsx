import { useEffect, useRef } from "react";
import { X } from "lucide-react";
import { cn } from "@/lib/utils";

// Native <dialog>: focus trap, Esc and inert background come from the browser.
export function Dialog({ open, onClose, title, children, className }: {
  open: boolean; onClose: () => void; title: string; children: React.ReactNode; className?: string;
}) {
  const ref = useRef<HTMLDialogElement>(null);
  useEffect(() => {
    const d = ref.current;
    if (!d) return;
    if (open && !d.open) d.showModal();
    if (!open && d.open) d.close();
  }, [open]);
  return (
    <dialog
      ref={ref}
      onClose={onClose}
      className={cn("m-auto w-[min(42rem,calc(100vw-1.5rem))] rounded-2xl border bg-card p-0 text-card-foreground shadow-2xl", className)}
    >
      <div className="flex items-center justify-between border-b px-5 py-3.5">
        <h2 className="text-base font-semibold">{title}</h2>
        <button type="button" onClick={onClose} className="inline-flex size-9 cursor-pointer items-center justify-center rounded-lg hover:bg-accent" aria-label="Close">
          <X className="size-4" />
        </button>
      </div>
      <div className="max-h-[75vh] overflow-y-auto p-5">{open && children}</div>
    </dialog>
  );
}
