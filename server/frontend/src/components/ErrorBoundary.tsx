import { Component, type ReactNode } from "react";
import { useT } from "@/lib/i18n";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";

function Message() {
  const { t } = useT();
  return (
    <Alert kind="error">
      <div className="font-semibold">{t("common.page_failed")}</div>
      <p className="mt-1">{t("common.page_failed_help")}</p>
      <Button className="mt-3" variant="outline" onClick={() => location.reload()}>
        {t("common.reload_page")}
      </Button>
    </Alert>
  );
}

/** An error in one page (for example a script of an older version that the updated server no longer has) must not take
 * the navigation and STOP with it. Give it a `key` per page, so that another page starts afresh. */
export class ErrorBoundary extends Component<{ children: ReactNode }, { failed: boolean }> {
  state = { failed: false };
  static getDerivedStateFromError() {
    return { failed: true };
  }
  render() {
    return this.state.failed ? <Message /> : this.props.children;
  }
}
