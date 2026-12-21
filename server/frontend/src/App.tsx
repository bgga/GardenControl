import { lazy, Suspense, useEffect, useState } from "react";
import { api, setUnauthorizedHandler } from "@/lib/api";
import { LangContext, type Lang } from "@/lib/i18n";
import { usePath } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import type { User } from "@/lib/types";
import { ErrorBoundary } from "@/components/ErrorBoundary";
import { Layout } from "@/components/Layout";
import { LoginPage } from "@/pages/Login";
import { DashboardPage } from "@/pages/Dashboard";
import { DevicesPage } from "@/pages/Devices";
import { DevicePage } from "@/pages/Device";
import { HistoryPage } from "@/pages/History";
import { CalendarPage } from "@/pages/Calendar";
import { MapPage } from "@/pages/map/MapPage";
import { AlarmsPage } from "@/pages/Alarms";
import { SettingsPage } from "@/pages/Settings";

// ECharts is only needed by the statistics page: separate chunk.
const StatsPage = lazy(() => import("@/pages/Stats").then((m) => ({ default: m.StatsPage })));

export function App() {
  const user = useStore((s) => s.user);
  const [checked, setChecked] = useState(false);
  const [lang, setLang] = useState<Lang>((localStorage.getItem("gc-lang") as Lang) || (navigator.language.startsWith("pl") ? "pl" : "en"));
  const path = usePath();

  useEffect(() => {
    setUnauthorizedHandler(() => store.setUser(null, ""));
    api.get<{ user: User; csrf: string }>("auth/me")
      .then((r) => {
        store.setUser(r.user, r.csrf);
        setLang(r.user.language);
      })
      .catch(() => store.setUser(null, ""))
      .finally(() => setChecked(true));
  }, []);
  useEffect(() => {
    document.documentElement.lang = lang;
    localStorage.setItem("gc-lang", lang);
  }, [lang]);
  useEffect(() => {
    if (user) api.get<{ unread: number }>("notifications?limit=1").then((r) => store.setUnread(r.unread)).catch(() => {});
  }, [user]);

  const changeLang = (l: Lang) => {
    setLang(l);
    if (user) api.patch("auth/me", { language: l }).catch(() => {});
  };

  let page: React.ReactNode;
  if (!checked) page = null;
  else if (!user) page = <LoginPage />;
  else {
    const m = path.match(/^\/devices\/([a-z0-9-]+)$/);
    const body = m ? <DevicePage id={m[1]} />
      : path === "/devices" ? <DevicesPage />
      : path === "/history" ? <HistoryPage />
      : path === "/stats" ? <StatsPage />
      : path === "/calendar" ? <CalendarPage />
      : path === "/map" ? <MapPage />
      : path === "/alarms" ? <AlarmsPage />
      : path === "/settings" ? <SettingsPage onLang={changeLang} />
      : <DashboardPage />;
    page = (
      <Layout onLang={changeLang}>
        <ErrorBoundary key={path}>
          <Suspense fallback={null}>{body}</Suspense>
        </ErrorBoundary>
      </Layout>
    );
  }
  return (
    <LangContext.Provider value={lang}>
      <ErrorBoundary>{page}</ErrorBoundary>
    </LangContext.Provider>
  );
}
