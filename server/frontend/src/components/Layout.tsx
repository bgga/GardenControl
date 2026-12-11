import { Bell, CalendarDays, Droplets, Gauge, History, LogOut, Map, Monitor, Moon, Settings, ShieldAlert, Sun, BarChart3, Cpu, X } from "lucide-react";
import { useEffect, useState } from "react";
import { api } from "@/lib/api";
import { useT, type Key } from "@/lib/i18n";
import { Link, usePath } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import { cn } from "@/lib/utils";
import { Button } from "@/components/ui/button";

const NAV: { to: string; key: Key; icon: typeof Gauge; mobile?: boolean }[] = [
  { to: "/", key: "nav.dashboard", icon: Gauge, mobile: true },
  { to: "/devices", key: "nav.devices", icon: Cpu, mobile: true },
  { to: "/history", key: "nav.history", icon: History },
  { to: "/stats", key: "nav.stats", icon: BarChart3, mobile: true },
  { to: "/calendar", key: "nav.calendar", icon: CalendarDays },
  { to: "/map", key: "nav.map", icon: Map },
  { to: "/alarms", key: "nav.alarms", icon: ShieldAlert, mobile: true },
  { to: "/settings", key: "nav.settings", icon: Settings },
];

type Theme = "light" | "dark" | "system";
function applyTheme(t: Theme) {
  localStorage.setItem("gc-theme", t);
  const dark = t === "dark" || (t === "system" && matchMedia("(prefers-color-scheme: dark)").matches);
  document.documentElement.classList.toggle("dark", dark);
}

export function Layout({ children, onLang }: { children: React.ReactNode; onLang: (l: "pl" | "en") => void }) {
  const { t, lang } = useT();
  const path = usePath();
  const user = useStore((s) => s.user);
  const ws = useStore((s) => s.ws);
  const unread = useStore((s) => s.unread);
  const alarmsOpen = useStore((s) => Object.values(s.devices).filter((d) => d.adopted && (d.state?.alarm || d.link.status === "offline")).length);
  const [theme, setTheme] = useState<Theme>((localStorage.getItem("gc-theme") as Theme) || "system");
  const [online, setOnline] = useState(navigator.onLine);
  useEffect(() => {
    const on = () => setOnline(true), off = () => setOnline(false);
    addEventListener("online", on);
    addEventListener("offline", off);
    return () => {
      removeEventListener("online", on);
      removeEventListener("offline", off);
    };
  }, []);
  const active = (to: string) => (to === "/" ? path === "/" : path.startsWith(to));
  const cycleTheme = () => {
    const next: Theme = theme === "light" ? "dark" : theme === "dark" ? "system" : "light";
    setTheme(next);
    applyTheme(next);
  };
  const ThemeIcon = theme === "light" ? Sun : theme === "dark" ? Moon : Monitor;
  const logout = async () => {
    try {
      await api.post("auth/logout");
    } finally {
      store.setUser(null, "");
    }
  };
  return (
    <div className="min-h-screen md:grid md:grid-cols-[15rem_1fr]">
      <aside className="sticky top-0 hidden h-screen flex-col border-r bg-card md:flex">
        <div className="flex items-center gap-2 px-4 py-4">
          <Droplets className="size-6 text-primary" />
          <div>
            <div className="font-semibold leading-none">{t("app.name")}</div>
            <div className="text-xs text-muted-foreground">{t("app.server")}</div>
          </div>
        </div>
        <nav className="flex flex-1 flex-col gap-0.5 px-2" aria-label="main">
          {NAV.map((n) => (
            <Link
              key={n.to}
              to={n.to}
              aria-current={active(n.to) ? "page" : undefined}
              className={cn(
                "flex items-center gap-3 rounded-md px-3 py-2 text-sm transition-colors",
                active(n.to) ? "bg-accent font-medium text-accent-foreground" : "text-muted-foreground hover:bg-accent/60 hover:text-foreground",
              )}
            >
              <n.icon className="size-4" />
              <span className="flex-1">{t(n.key)}</span>
              {n.to === "/alarms" && alarmsOpen > 0 && <span className="rounded-full bg-destructive px-1.5 text-xs text-destructive-foreground">{alarmsOpen}</span>}
            </Link>
          ))}
        </nav>
        <div className="border-t p-3 text-xs text-muted-foreground">
          {user?.username} · {t(`set.role.${user?.role ?? "viewer"}` as Key)}
        </div>
      </aside>
      <div className="flex min-w-0 flex-col pb-16 md:pb-0">
        <header className="sticky top-0 z-20 flex items-center gap-2 border-b bg-background/90 px-3 py-2 backdrop-blur md:px-6">
          <div className="flex items-center gap-2 md:hidden">
            <Droplets className="size-5 text-primary" />
            <span className="font-semibold">{t("app.name")}</span>
          </div>
          <div className="flex-1" />
          <span className={cn("flex items-center gap-1.5 text-xs", ws === "live" ? "text-success" : "text-warning")} aria-live="polite">
            <span className={cn("size-2 rounded-full", ws === "live" ? "bg-success" : "animate-pulse bg-warning")} />
            <span className="hidden sm:inline">{ws === "live" ? t("ws.live") : t("ws.reconnecting")}</span>
          </span>
          <Button variant="ghost" size="sm" onClick={() => onLang(lang === "pl" ? "en" : "pl")} aria-label={t("set.language")}>
            {lang === "pl" ? "EN" : "PL"}
          </Button>
          <Button variant="ghost" size="icon" onClick={cycleTheme} aria-label={t(`theme.${theme}` as Key)} title={t(`theme.${theme}` as Key)}>
            <ThemeIcon />
          </Button>
          <Link to="/alarms" className="relative inline-flex size-9 items-center justify-center rounded-md hover:bg-accent" aria-label={t("notif.title")}>
            <Bell className="size-4" />
            {unread > 0 && <span className="absolute right-1 top-1 rounded-full bg-destructive px-1 text-[10px] text-destructive-foreground">{unread > 99 ? "99+" : unread}</span>}
          </Link>
          <Button variant="ghost" size="icon" onClick={logout} aria-label={t("nav.logout")} title={t("nav.logout")}>
            <LogOut />
          </Button>
        </header>
        {!online && <div className="bg-warning/30 px-4 py-1 text-center text-xs">{t("pwa.offline")}</div>}
        <main className="mx-auto w-full max-w-7xl flex-1 p-3 md:p-6">{children}</main>
      </div>
      <nav className="fixed inset-x-0 bottom-0 z-30 grid grid-cols-5 border-t bg-card pb-[env(safe-area-inset-bottom)] md:hidden" aria-label="mobile">
        {NAV.filter((n) => n.mobile).map((n) => (
          <Link key={n.to} to={n.to} className={cn("flex flex-col items-center gap-0.5 py-2 text-[11px]", active(n.to) ? "text-primary" : "text-muted-foreground")}>
            <n.icon className="size-5" />
            {t(n.key)}
          </Link>
        ))}
        <Link to="/settings" className={cn("flex flex-col items-center gap-0.5 py-2 text-[11px]", active("/settings") ? "text-primary" : "text-muted-foreground")}>
          <Settings className="size-5" />
          {t("nav.more")}
        </Link>
      </nav>
      <Toasts />
    </div>
  );
}

function Toasts() {
  const toasts = useStore((s) => s.toasts);
  return (
    <div className="fixed bottom-20 right-3 z-50 flex w-[min(24rem,calc(100vw-1.5rem))] flex-col gap-2 md:bottom-4" aria-live="polite">
      {toasts.map((x) => (
        <div
          key={x.id}
          className={cn(
            "flex items-start gap-2 rounded-lg border bg-card px-3 py-2 text-sm shadow-lg",
            x.kind === "error" && "border-destructive/60",
            x.kind === "warn" && "border-warning/70",
            x.kind === "ok" && "border-success/60",
          )}
        >
          <span className="flex-1">{x.text}</span>
          <button type="button" onClick={() => store.dismiss(x.id)} aria-label="close" className="cursor-pointer">
            <X className="size-4" />
          </button>
        </div>
      ))}
    </div>
  );
}
