import {
  BarChart3, Bell, CalendarDays, Cpu, Droplets, Gauge, History, LogOut, Map, Menu, Monitor, Moon, Settings,
  ShieldAlert, Sun, X, CheckCircle2, AlertTriangle, OctagonAlert, type LucideIcon,
} from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { api } from "@/lib/api";
import { useT, type Key } from "@/lib/i18n";
import { Link, usePath } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import { cn } from "@/lib/utils";
import { StatusDot } from "@/components/Kit";

type NavItem = { to: string; key: Key; icon: LucideIcon; group: "overview" | "data" | "system"; mobile?: boolean };
const NAV: NavItem[] = [
  { to: "/", key: "nav.dashboard", icon: Gauge, group: "overview", mobile: true },
  { to: "/devices", key: "nav.devices", icon: Cpu, group: "overview", mobile: true },
  { to: "/alarms", key: "nav.alarms", icon: ShieldAlert, group: "overview", mobile: true },
  { to: "/history", key: "nav.history", icon: History, group: "data" },
  { to: "/stats", key: "nav.stats", icon: BarChart3, group: "data", mobile: true },
  { to: "/calendar", key: "nav.calendar", icon: CalendarDays, group: "data" },
  { to: "/map", key: "nav.map", icon: Map, group: "data" },
  { to: "/settings", key: "nav.settings", icon: Settings, group: "system" },
];
const GROUPS = ["overview", "data", "system"] as const;

type Theme = "light" | "dark" | "system";
function applyTheme(t: Theme) {
  localStorage.setItem("gc-theme", t);
  const dark = t === "dark" || (t === "system" && matchMedia("(prefers-color-scheme: dark)").matches);
  document.documentElement.classList.toggle("dark", dark);
}

function Brand({ compact }: { compact?: boolean }) {
  const { t } = useT();
  return (
    <div className="flex items-center gap-2.5">
      <span className="inline-flex size-9 items-center justify-center rounded-xl bg-gradient-to-br from-primary to-water text-primary-foreground shadow-sm" aria-hidden>
        <Droplets className="size-5" />
      </span>
      <div className="leading-tight">
        <div className="font-bold">{t("app.name")}</div>
        {!compact && <div className="text-xs text-muted-foreground">{t("app.server")}</div>}
      </div>
    </div>
  );
}

export function Layout({ children, onLang }: { children: React.ReactNode; onLang: (l: "pl" | "en") => void }) {
  const { t, lang } = useT();
  const path = usePath();
  const user = useStore((s) => s.user);
  const ws = useStore((s) => s.ws);
  const unread = useStore((s) => s.unread);
  const alarmsOpen = useStore((s) => [...s.devices.values()].filter((d) => d.adopted && (d.state?.alarm || d.link.status === "offline")).length);
  const [theme, setTheme] = useState<Theme>((localStorage.getItem("gc-theme") as Theme) || "system");
  const [online, setOnline] = useState(navigator.onLine);
  const [sheet, setSheet] = useState(false);
  useEffect(() => {
    const on = () => setOnline(true), off = () => setOnline(false);
    addEventListener("online", on);
    addEventListener("offline", off);
    return () => {
      removeEventListener("online", on);
      removeEventListener("offline", off);
    };
  }, []);
  useEffect(() => setSheet(false), [path]);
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
  const live = ws === "live";
  const initials = (user?.username ?? "?").slice(0, 2).toUpperCase();
  const prefs = (
    <div className="flex items-center gap-1">
      <IconButton label={t(`theme.${theme}` as Key)} onClick={cycleTheme}>
        <ThemeIcon />
      </IconButton>
      <IconButton label={t("set.language")} onClick={() => onLang(lang === "pl" ? "en" : "pl")}>
        <span className="text-xs font-bold">{lang === "pl" ? "EN" : "PL"}</span>
      </IconButton>
      <IconButton label={t("nav.logout")} onClick={logout}>
        <LogOut />
      </IconButton>
    </div>
  );

  return (
    <div className="min-h-screen md:grid md:grid-cols-[16rem_1fr]">
      <aside className="sticky top-0 hidden h-screen flex-col border-r bg-card/70 backdrop-blur md:flex">
        <div className="px-5 py-5">
          <Brand />
        </div>
        <nav className="flex flex-1 flex-col gap-5 overflow-y-auto px-3" aria-label="main">
          {GROUPS.map((g) => (
            <div key={g} className="grid gap-0.5">
              <div className="px-3 pb-1 text-[11px] font-semibold uppercase tracking-wider text-muted-foreground/80">{t(`nav.group.${g}` as Key)}</div>
              {NAV.filter((n) => n.group === g).map((n) => (
                <NavLink key={n.to} n={n} active={active(n.to)} badge={n.to === "/alarms" ? alarmsOpen : 0} />
              ))}
            </div>
          ))}
        </nav>
        <div className="m-3 flex items-center gap-2 rounded-xl border bg-card p-2.5">
          <span className="inline-flex size-9 shrink-0 items-center justify-center rounded-full bg-primary/12 text-xs font-bold text-primary" aria-hidden>
            {initials}
          </span>
          <div className="min-w-0 flex-1 leading-tight">
            <div className="truncate text-sm font-semibold">{user?.username}</div>
            <div className="truncate text-xs text-muted-foreground">{t(`set.role.${user?.role ?? "viewer"}` as Key)}</div>
          </div>
        </div>
        <div className="flex justify-center border-t px-3 py-2">{prefs}</div>
      </aside>

      <div className="flex min-w-0 flex-col pb-[calc(4.25rem+env(safe-area-inset-bottom))] md:pb-0">
        <header className="sticky top-0 z-20 flex h-14 items-center gap-2 border-b bg-background/80 px-3 backdrop-blur-md md:px-6">
          <div className="md:hidden">
            <Brand compact />
          </div>
          <div className="flex-1" />
          <span
            className={cn(
              "inline-flex items-center gap-2 rounded-full border px-2.5 py-1 text-xs font-semibold",
              live ? "border-success/25 bg-success/10 text-success" : "border-warning/40 bg-warning/15 text-foreground",
            )}
            aria-live="polite"
          >
            <StatusDot tone={live ? "success" : "warning"} live />
            <span className="hidden sm:inline">{live ? t("ws.live") : t("ws.reconnecting")}</span>
          </span>
          <Link
            to="/alarms"
            className="relative inline-flex size-10 items-center justify-center rounded-lg text-muted-foreground transition-colors hover:bg-accent hover:text-foreground"
            aria-label={t("notif.title")}
            title={t("notif.title")}
          >
            <Bell className="size-5" />
            {unread > 0 && (
              <span className="absolute right-1 top-1 min-w-4 rounded-full bg-destructive px-1 text-center text-[10px] font-bold leading-4 text-destructive-foreground">
                {unread > 99 ? "99+" : unread}
              </span>
            )}
          </Link>
          <div className="md:hidden">
            <IconButton label={t("nav.menu")} onClick={() => setSheet(true)}>
              <Menu />
            </IconButton>
          </div>
        </header>
        {!online && <div className="border-b border-warning/40 bg-warning/15 px-4 py-1.5 text-center text-xs font-medium">{t("pwa.offline")}</div>}
        <main className="mx-auto w-full max-w-7xl flex-1 px-3 py-4 md:px-8 md:py-7">{children}</main>
      </div>

      <nav className="fixed inset-x-0 bottom-0 z-30 grid grid-cols-5 border-t bg-card/95 pb-[env(safe-area-inset-bottom)] backdrop-blur md:hidden" aria-label="mobile">
        {NAV.filter((n) => n.mobile).map((n) => (
          <Link
            key={n.to}
            to={n.to}
            aria-current={active(n.to) ? "page" : undefined}
            className={cn("relative flex min-h-14 flex-col items-center justify-center gap-0.5 text-[11px] font-semibold", active(n.to) ? "text-primary" : "text-muted-foreground")}
          >
            {active(n.to) && <span className="absolute inset-x-5 top-0 h-0.5 rounded-b-full bg-primary" aria-hidden />}
            <span className="relative">
              <n.icon className="size-5" />
              {n.to === "/alarms" && alarmsOpen > 0 && (
                <span className="absolute -right-2 -top-1.5 min-w-4 rounded-full bg-destructive px-1 text-center text-[10px] leading-4 text-destructive-foreground">{alarmsOpen}</span>
              )}
            </span>
            {t(n.key)}
          </Link>
        ))}
        <button
          type="button"
          onClick={() => setSheet(true)}
          className={cn("flex min-h-14 cursor-pointer flex-col items-center justify-center gap-0.5 text-[11px] font-semibold", sheet ? "text-primary" : "text-muted-foreground")}
        >
          <Menu className="size-5" />
          {t("nav.more")}
        </button>
      </nav>

      <MobileSheet open={sheet} onClose={() => setSheet(false)} title={t("nav.menu")}>
        <div className="grid grid-cols-2 gap-2">
          {NAV.filter((n) => !n.mobile).map((n) => (
            <Link
              key={n.to}
              to={n.to}
              className={cn(
                "flex items-center gap-2.5 rounded-xl border p-3 text-sm font-semibold",
                active(n.to) ? "border-primary/40 bg-primary/8 text-primary" : "bg-card",
              )}
            >
              <n.icon className="size-5" />
              {t(n.key)}
            </Link>
          ))}
        </div>
        <div className="mt-4 flex items-center justify-between gap-2 rounded-xl border p-2.5">
          <div className="flex min-w-0 items-center gap-2">
            <span className="inline-flex size-9 shrink-0 items-center justify-center rounded-full bg-primary/12 text-xs font-bold text-primary" aria-hidden>
              {initials}
            </span>
            <div className="min-w-0 leading-tight">
              <div className="truncate text-sm font-semibold">{user?.username}</div>
              <div className="truncate text-xs text-muted-foreground">{t(`set.role.${user?.role ?? "viewer"}` as Key)}</div>
            </div>
          </div>
          {prefs}
        </div>
      </MobileSheet>
      <Toasts />
    </div>
  );
}

function NavLink({ n, active, badge }: { n: NavItem; active: boolean; badge: number }) {
  const { t } = useT();
  return (
    <Link
      to={n.to}
      aria-current={active ? "page" : undefined}
      className={cn(
        "group relative flex min-h-10 items-center gap-3 rounded-lg px-3 text-sm font-medium transition-colors duration-150",
        active ? "bg-primary/10 font-semibold text-primary" : "text-muted-foreground hover:bg-accent hover:text-foreground",
      )}
    >
      {active && <span className="absolute inset-y-2 left-0 w-1 rounded-r-full bg-primary" aria-hidden />}
      <n.icon className="size-[18px]" />
      <span className="flex-1">{t(n.key)}</span>
      {badge > 0 && <span className="rounded-full bg-destructive px-1.5 text-xs font-bold text-destructive-foreground">{badge}</span>}
    </Link>
  );
}

function IconButton({ label, onClick, children }: { label: string; onClick: () => void; children: React.ReactNode }) {
  return (
    <button
      type="button"
      onClick={onClick}
      aria-label={label}
      title={label}
      className="inline-flex size-10 cursor-pointer items-center justify-center rounded-lg text-muted-foreground transition-colors hover:bg-accent hover:text-foreground [&_svg]:size-[18px]"
    >
      {children}
    </button>
  );
}

/** Bottom sheet on phones (native <dialog>: focus trap, Esc, inert background). */
function MobileSheet({ open, onClose, title, children }: { open: boolean; onClose: () => void; title: string; children: React.ReactNode }) {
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
      onClick={(e) => e.target === ref.current && onClose()}
      className="mx-0 mb-0 mt-auto w-full max-w-none rounded-t-2xl border bg-card p-0 text-card-foreground shadow-2xl md:hidden"
    >
      <div className="mx-auto mt-2 h-1 w-10 rounded-full bg-muted-foreground/30" aria-hidden />
      <div className="flex items-center justify-between px-4 pt-2">
        <h2 className="font-semibold">{title}</h2>
        <IconButton label="Close" onClick={onClose}>
          <X />
        </IconButton>
      </div>
      <div className="p-4 pb-[calc(1rem+env(safe-area-inset-bottom))]">{open && children}</div>
    </dialog>
  );
}

function Toasts() {
  const toasts = useStore((s) => s.toasts);
  return (
    <div className="fixed bottom-[calc(5rem+env(safe-area-inset-bottom))] right-3 z-50 flex w-[min(24rem,calc(100vw-1.5rem))] flex-col gap-2 md:bottom-5 md:right-5" aria-live="polite">
      {toasts.map((x) => {
        const Icon = x.kind === "error" ? OctagonAlert : x.kind === "warn" ? AlertTriangle : CheckCircle2;
        return (
          <div key={x.id} className="flex items-start gap-2.5 rounded-xl border bg-card px-3.5 py-3 text-sm shadow-lg">
            <Icon className={cn("mt-0.5 size-4 shrink-0", x.kind === "error" ? "text-destructive" : x.kind === "warn" ? "text-warning" : "text-success")} aria-hidden />
            <span className="flex-1">{x.text}</span>
            <button type="button" onClick={() => store.dismiss(x.id)} aria-label="close" className="-m-1 inline-flex size-7 cursor-pointer items-center justify-center rounded-md hover:bg-accent">
              <X className="size-4" />
            </button>
          </div>
        );
      })}
    </div>
  );
}
