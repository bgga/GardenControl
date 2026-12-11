import { Droplets } from "lucide-react";
import { useEffect, useState } from "react";
import { api, ApiError } from "@/lib/api";
import { useT } from "@/lib/i18n";
import { store } from "@/lib/store";
import type { User } from "@/lib/types";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from "@/components/ui/card";
import { Field, Input } from "@/components/ui/input";

export function LoginPage() {
  const { t } = useT();
  const [setup, setSetup] = useState<{ needed: boolean; active: boolean } | null>(null);
  const [username, setUsername] = useState("");
  const [password, setPassword] = useState("");
  const [code, setCode] = useState("");
  const [err, setErr] = useState("");
  const [busy, setBusy] = useState(false);
  useEffect(() => {
    api.get<{ needed: boolean; active: boolean }>("setup").then(setSetup).catch(() => setSetup({ needed: false, active: false }));
  }, []);
  const submit = async (e: React.FormEvent) => {
    e.preventDefault();
    setBusy(true);
    setErr("");
    try {
      const r = setup?.needed
        ? await api.post<{ user: User; csrf: string }>("setup", { code, username, password })
        : await api.post<{ user: User; csrf: string }>("auth/login", { username, password });
      store.setUser(r.user, r.csrf);
    } catch (e) {
      if (e instanceof ApiError && e.code === "rate_limited") setErr(t("login.throttled", { s: String(e.body.retry_after ?? "") }));
      else if (e instanceof ApiError && e.code === "weak_password") setErr(t("err.weak_password"));
      else if (e instanceof ApiError && e.code === "setup_closed") setErr(t("setup.closed"));
      else if (e instanceof ApiError && e.status === 0) setErr(t("err.network"));
      else setErr(t("login.failed"));
    } finally {
      setBusy(false);
    }
  };
  const isSetup = !!setup?.needed;
  return (
    <div className="flex min-h-screen items-center justify-center p-4">
      <Card className="w-full max-w-sm">
        <CardHeader>
          <div className="mb-2 flex items-center gap-2 text-primary">
            <Droplets className="size-7" />
            <span className="text-lg font-semibold text-foreground">{t("app.name")}</span>
          </div>
          <CardTitle>{isSetup ? t("setup.title") : t("login.title")}</CardTitle>
          {isSetup && <CardDescription>{t("setup.intro")}</CardDescription>}
        </CardHeader>
        <CardContent>
          {isSetup && !setup?.active ? (
            <Alert kind="warn">{t("setup.closed")}</Alert>
          ) : (
            <form onSubmit={submit} className="grid gap-3">
              {isSetup && (
                <Field label={t("setup.code")}>
                  <Input value={code} onChange={(e) => setCode(e.target.value)} autoComplete="one-time-code" placeholder="XXXXX-XXXXX" required />
                </Field>
              )}
              <Field label={t("login.username")}>
                <Input value={username} onChange={(e) => setUsername(e.target.value)} autoComplete="username" required />
              </Field>
              <Field label={t("login.password")} hint={isSetup ? t("pw.rule") : undefined}>
                <Input type="password" value={password} onChange={(e) => setPassword(e.target.value)} autoComplete={isSetup ? "new-password" : "current-password"} required />
              </Field>
              {err && <Alert kind="error">{err}</Alert>}
              <Button type="submit" disabled={busy || setup === null}>
                {isSetup ? t("setup.submit") : t("login.submit")}
              </Button>
            </form>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
