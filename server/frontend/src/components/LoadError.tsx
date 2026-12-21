import { RefreshCw } from "lucide-react";
import type { ApiError } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { useT } from "@/lib/i18n";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";

interface Query { data: unknown; error: ApiError | null; loading: boolean; reload: () => unknown }

/** Says that data could not be loaded (an empty list would look like "nothing there") and offers another try. */
export function LoadError({ q }: { q: Query }) {
  const { t, lang } = useT();
  if (!q.error) return null;
  return (
    <Alert kind="error">
      <div className="flex flex-wrap items-center gap-x-4 gap-y-2">
        <span className="min-w-0 flex-1">
          {t(q.data ? "common.refresh_failed" : "common.load_failed")} {errorText(lang, q.error)}
        </span>
        <Button size="sm" variant="outline" onClick={() => q.reload()} disabled={q.loading}>
          <RefreshCw className={q.loading ? "animate-spin" : undefined} /> {t("common.retry")}
        </Button>
      </div>
    </Alert>
  );
}

/** For a view that has nothing to show without its data. */
export function Loading({ q }: { q: Query }) {
  const { t } = useT();
  return q.error ? <LoadError q={q} /> : <p className="text-sm text-muted-foreground">{t("common.loading")}</p>;
}
