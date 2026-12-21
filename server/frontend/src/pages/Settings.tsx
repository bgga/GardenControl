import { Download, RefreshCw, Trash2, Upload } from "lucide-react";
import { useEffect, useRef, useState } from "react";
import { api, ApiError, setCsrf } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { defaultImageId, defaultReleaseTag, newestFirst } from "@/lib/firmware";
import { dateTime } from "@/lib/format";
import { useApi } from "@/lib/hooks";
import { useT, type Key, type Lang } from "@/lib/i18n";
import { store, useStore } from "@/lib/store";
import type { Role } from "@/lib/types";
import { WeatherCard } from "@/pages/weather";
import { Loading, LoadError } from "@/components/LoadError";
import { Alert } from "@/components/ui/alert";
import { Badge } from "@/components/ui/badge";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Field, Input, Select } from "@/components/ui/input";
import { Switch } from "@/components/ui/switch";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";
import { Tabs } from "@/components/ui/tabs";

type Tab = "general" | "account" | "users" | "backup" | "firmware" | "audit" | "system";

export function SettingsPage({ onLang }: { onLang: (l: Lang) => void }) {
  const { t } = useT();
  const user = useStore((s) => s.user);
  const isAdmin = user?.role === "admin";
  const [tab, setTab] = useState<Tab>("general");
  const items: { value: Tab; label: string }[] = [
    { value: "general", label: t("set.general") },
    { value: "account", label: t("set.account") },
    ...(isAdmin ? ([{ value: "users", label: t("set.users") }, { value: "backup", label: t("set.backup") }] as const) : []),
    { value: "firmware", label: t("set.firmware") },
    ...(isAdmin ? ([{ value: "audit", label: t("set.audit") }] as const) : []),
    { value: "system", label: t("set.system") },
  ];
  return (
    <div className="grid gap-4">
      <h1 className="text-2xl font-bold md:text-[1.75rem]">{t("set.title")}</h1>
      <Tabs<Tab> value={tab} onChange={setTab} items={items} />
      {tab === "general" && <General isAdmin={isAdmin} />}
      {tab === "account" && <Account onLang={onLang} />}
      {tab === "users" && isAdmin && <Users />}
      {tab === "backup" && isAdmin && <Backups />}
      {tab === "firmware" && <Firmware isAdmin={isAdmin} />}
      {tab === "audit" && isAdmin && <Audit />}
      {tab === "system" && <System />}
    </div>
  );
}

interface SettingsDoc {
  water_price_per_m3: number | null; currency: string; timezone: string; retention_days: number;
  notifications: { webhook_url: string; min_level: string };
  weather: { enabled: boolean; latitude: number | null; longitude: number | null; reference_et0_mm: number; rain_skip_mm: number; frost_c: number };
}

function General({ isAdmin }: { isAdmin: boolean }) {
  const { t, lang } = useT();
  const s = useApi<SettingsDoc>("settings");
  const [f, setF] = useState<SettingsDoc | null>(null);
  useEffect(() => setF(s.data), [s.data]);
  if (!f) return <Loading q={s} />;
  const save = async () => {
    try {
      setF(await api.put<SettingsDoc>("settings", f));
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
  };
  const num = (v: string) => (v === "" ? null : Number(v));
  return (
    <div className="grid gap-4 lg:grid-cols-2">
      <Card>
        <CardContent className="grid gap-3 pt-4">
          <Field label={t("set.price")}>
            <Input type="number" min={0} step="0.01" value={f.water_price_per_m3 ?? ""} disabled={!isAdmin} onChange={(e) => setF({ ...f, water_price_per_m3: num(e.target.value) })} />
          </Field>
          <Field label={t("set.currency")}>
            <Input value={f.currency} maxLength={3} disabled={!isAdmin} onChange={(e) => setF({ ...f, currency: e.target.value.toUpperCase() })} />
          </Field>
          <Field label={t("set.timezone")}>
            <Input value={f.timezone} disabled={!isAdmin} onChange={(e) => setF({ ...f, timezone: e.target.value })} />
          </Field>
          <Field label={t("set.retention")}>
            <Input type="number" min={0} value={f.retention_days} disabled={!isAdmin} onChange={(e) => setF({ ...f, retention_days: Number(e.target.value) })} />
          </Field>
          <Field label={t("set.webhook")}>
            <Input value={f.notifications.webhook_url} disabled={!isAdmin} placeholder="https://ntfy.example/garden" onChange={(e) => setF({ ...f, notifications: { ...f.notifications, webhook_url: e.target.value } })} />
          </Field>
          <Field label={t("set.min_level")}>
            <Select value={f.notifications.min_level} disabled={!isAdmin} onChange={(e) => setF({ ...f, notifications: { ...f.notifications, min_level: e.target.value } })}>
              {["info", "warning", "critical"].map((l) => (
                <option key={l}>{l}</option>
              ))}
            </Select>
          </Field>
        </CardContent>
      </Card>
      <div className="grid gap-4">
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("set.weather")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-3">
            <Alert>{t("set.weather_note")}</Alert>
            <label className="flex items-center gap-2 text-sm">
              <Switch checked={f.weather.enabled} disabled={!isAdmin} onChange={(v) => setF({ ...f, weather: { ...f.weather, enabled: v } })} label={t("set.weather_enable")} />
              {t("set.weather_enable")}
            </label>
            <div className="grid grid-cols-2 gap-2">
              <Field label={t("set.lat")}>
                <Input type="number" step="0.0001" value={f.weather.latitude ?? ""} disabled={!isAdmin} onChange={(e) => setF({ ...f, weather: { ...f.weather, latitude: num(e.target.value) } })} />
              </Field>
              <Field label={t("set.lon")}>
                <Input type="number" step="0.0001" value={f.weather.longitude ?? ""} disabled={!isAdmin} onChange={(e) => setF({ ...f, weather: { ...f.weather, longitude: num(e.target.value) } })} />
              </Field>
              <Field label={t("set.ref_et0")}>
                <Input type="number" step="0.1" value={f.weather.reference_et0_mm} disabled={!isAdmin} onChange={(e) => setF({ ...f, weather: { ...f.weather, reference_et0_mm: Number(e.target.value) } })} />
              </Field>
              <Field label={t("set.rain_skip")}>
                <Input type="number" step="0.5" value={f.weather.rain_skip_mm} disabled={!isAdmin} onChange={(e) => setF({ ...f, weather: { ...f.weather, rain_skip_mm: Number(e.target.value) } })} />
              </Field>
              <Field label={t("set.frost")}>
                <Input type="number" step="0.5" value={f.weather.frost_c} disabled={!isAdmin} onChange={(e) => setF({ ...f, weather: { ...f.weather, frost_c: Number(e.target.value) } })} />
              </Field>
            </div>
            {isAdmin && f.weather.enabled && (
              <Button variant="outline" onClick={() => api.post("weather/refresh").then(() => store.toast("ok", t("common.saved"))).catch((e) => store.toast("error", errorText(lang, e)))}>
                {t("common.refresh")}
              </Button>
            )}
          </CardContent>
        </Card>
        <WeatherCard />
      </div>
      {isAdmin && (
        <div className="lg:col-span-2">
          <Button onClick={save}>{t("common.save")}</Button>
        </div>
      )}
    </div>
  );
}

function Account({ onLang }: { onLang: (l: Lang) => void }) {
  const { t, lang } = useT();
  const [cur, setCur] = useState("");
  const [next, setNext] = useState("");
  return (
    <div className="grid gap-4 lg:grid-cols-2">
      <Card>
        <CardContent className="grid gap-3 pt-4">
          <Field label={t("set.language")}>
            <Select value={lang} onChange={(e) => onLang(e.target.value as Lang)}>
              <option value="pl">Polski</option>
              <option value="en">English</option>
            </Select>
          </Field>
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("set.change_pw")}</CardTitle>
        </CardHeader>
        <CardContent>
          <form
            className="grid gap-3"
            onSubmit={async (e) => {
              e.preventDefault();
              try {
                const r = await api.post<{ csrf: string }>("auth/password", { current: cur, new: next });
                setCsrf(r.csrf);
                setCur("");
                setNext("");
                store.toast("ok", t("common.saved"));
              } catch (err) {
                store.toast("error", errorText(lang, err));
              }
            }}
          >
            <Field label={t("set.current_pw")}>
              <Input type="password" autoComplete="current-password" value={cur} onChange={(e) => setCur(e.target.value)} required />
            </Field>
            <Field label={t("set.new_pw")} hint={t("pw.rule")}>
              <Input type="password" autoComplete="new-password" value={next} onChange={(e) => setNext(e.target.value)} minLength={10} required />
            </Field>
            <Button type="submit">{t("set.change_pw")}</Button>
          </form>
        </CardContent>
      </Card>
    </div>
  );
}

function Users() {
  const { t, lang } = useT();
  const u = useApi<{ users: { id: number; username: string; role: Role; disabled: number; created_at: number }[] }>("users");
  const [nu, setNu] = useState({ username: "", password: "", role: "viewer" as Role });
  const run = async (fn: () => Promise<unknown>) => {
    try {
      await fn();
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    u.reload();
  };
  return (
    <div className="grid gap-4">
      <LoadError q={u} />
      <Card>
        <CardContent className="pt-4">
          <Table>
            <THead>
              <TR>
                <TH>{t("login.username")}</TH>
                <TH>{t("set.role")}</TH>
                <TH>{t("set.disabled")}</TH>
                <TH />
              </TR>
            </THead>
            <TBody>
              {(u.data?.users ?? []).map((x) => (
                <TR key={x.id}>
                  <TD className="font-medium">{x.username}</TD>
                  <TD>
                    <Select value={x.role} onChange={(e) => run(() => api.patch(`users/${x.id}`, { role: e.target.value }))} className="w-48" aria-label={t("set.role")}>
                      {(["admin", "operator", "viewer"] as const).map((r) => (
                        <option key={r} value={r}>
                          {t(`set.role.${r}` as Key)}
                        </option>
                      ))}
                    </Select>
                  </TD>
                  <TD>
                    <Switch checked={!!x.disabled} onChange={(v) => run(() => api.patch(`users/${x.id}`, { disabled: v }))} label={t("set.disabled")} />
                  </TD>
                  <TD>
                    <Button size="sm" variant="ghost" onClick={() => run(() => api.del(`users/${x.id}`))}>
                      {t("common.delete")}
                    </Button>
                  </TD>
                </TR>
              ))}
            </TBody>
          </Table>
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("set.add_user")}</CardTitle>
        </CardHeader>
        <CardContent>
          <form
            className="flex flex-wrap items-end gap-2"
            onSubmit={(e) => {
              e.preventDefault();
              run(async () => {
                await api.post("users", nu);
                setNu({ username: "", password: "", role: "viewer" });
              });
            }}
          >
            <Field label={t("login.username")}>
              <Input value={nu.username} onChange={(e) => setNu({ ...nu, username: e.target.value })} pattern="[A-Za-z0-9_.\-]+" required />
            </Field>
            <Field label={t("login.password")}>
              <Input type="password" autoComplete="new-password" value={nu.password} onChange={(e) => setNu({ ...nu, password: e.target.value })} minLength={10} required />
            </Field>
            <Field label={t("set.role")}>
              <Select value={nu.role} onChange={(e) => setNu({ ...nu, role: e.target.value as Role })}>
                {(["viewer", "operator", "admin"] as const).map((r) => (
                  <option key={r} value={r}>
                    {t(`set.role.${r}` as Key)}
                  </option>
                ))}
              </Select>
            </Field>
            <Button type="submit">{t("common.add")}</Button>
          </form>
        </CardContent>
      </Card>
    </div>
  );
}

function Backups() {
  const { t, lang } = useT();
  const b = useApi<{ backups: { name: string; size: number; mtime: number }[]; restore_pending: boolean }>("backups");
  const ref = useRef<HTMLInputElement>(null);
  const run = async (fn: () => Promise<unknown>) => {
    try {
      await fn();
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    b.reload();
  };
  return (
    <Card>
      <CardContent className="grid gap-3 pt-4">
        <div className="flex flex-wrap gap-2">
          <Button onClick={() => run(() => api.post("backups?secrets=0"))}>{t("set.backup_create")}</Button>
          <Button variant="outline" onClick={() => run(() => api.post("backups?secrets=1"))}>
            {t("set.backup_create_secrets")}
          </Button>
          <input ref={ref} type="file" accept=".sqlite,application/vnd.sqlite3,application/octet-stream" className="hidden" onChange={(e) => e.target.files?.[0] && run(() => api.upload("POST", "backups/restore", e.target.files![0], "application/octet-stream"))} />
          <Button variant="outline" onClick={() => ref.current?.click()}>
            <Upload /> {t("set.restore")}
          </Button>
        </div>
        <LoadError q={b} />
        <Alert kind="warn">{t("set.backup_secrets_warn")}</Alert>
        <p className="text-xs text-muted-foreground">{t("set.restore_note")}</p>
        {b.data?.restore_pending && <Alert kind="warn">{t("set.restore_pending")}</Alert>}
        <Table>
          <TBody>
            {(b.data?.backups ?? []).map((x) => (
              <TR key={x.name}>
                <TD className="font-mono text-xs">{x.name}</TD>
                <TD>{(x.size / 1024).toFixed(0)} KiB</TD>
                <TD>{dateTime(x.mtime, lang)}</TD>
                <TD>
                  <a className="inline-flex items-center gap-1 text-primary" href={`/api/backups/${encodeURIComponent(x.name)}`} download>
                    <Download className="size-4" />
                  </a>
                </TD>
              </TR>
            ))}
          </TBody>
        </Table>
      </CardContent>
    </Card>
  );
}

type FwImage = { id: number; version: string; sha256: string; size: number; notes: string; uploaded_at: number; source: string; release_tag: string; verified: number; kind: string };
type FwDevice = { device_id: string; name: string; fw_version: string; proto: number; simulated: number };
type FwJob = { state: "uploading" | "restarting" | "done" | "failed"; version: string; from_version: string; image_id?: number; started: number; finished?: number; error: string; detail: string };
type FwRelease = { tag: string; version: string; prerelease: boolean; published_at: number; imported: boolean };
type FwReleases = { repo: string; fetched_at: number; releases: FwRelease[] };

function Firmware({ isAdmin }: { isAdmin: boolean }) {
  const { t, lang } = useT();
  const f = useApi<{ images: FwImage[]; devices: FwDevice[]; ota_available: boolean; jobs: Record<string, FwJob> }>("firmware");
  const ref = useRef<HTMLInputElement>(null);
  // Firmware releases of the configured GitHub repository (only admins can import; the server caches the list).
  const rel = useApi<FwReleases>(isAdmin ? "firmware/releases" : null);
  const releases = rel.data?.releases ?? [];
  const [tag, setTag] = useState("");
  const [manualTag, setManualTag] = useState("");
  const [busy, setBusy] = useState(false);
  const [listBusy, setListBusy] = useState(false);
  // Without a list (GitHub unreachable, rate limit) the tag can still be typed in. Default: the newest stable release.
  const chosen = rel.data ? (releases.some((r) => r.tag === tag) ? tag : defaultReleaseTag(releases, (f.data?.devices ?? []).map((d) => d.fw_version))) : manualTag.trim();
  // Release flags known only from the list; null when it is unavailable.
  const stableTags = rel.data ? new Set(releases.filter((r) => !r.prerelease).map((r) => r.tag)) : null;
  const preTags = new Set(releases.filter((r) => r.prerelease).map((r) => r.tag));
  const [pick, setPick] = useState<Record<string, number>>({});
  const jobs = f.data?.jobs ?? {};
  // "restarting" lasts until the controller confirms the new version or goes back (about a minute, at most 15).
  const uploading = Object.values(jobs).some((j) => j.state === "uploading" || j.state === "restarting");
  useEffect(() => {
    if (!uploading) return;
    const id = setInterval(() => f.reload(), 2000);
    return () => clearInterval(id);
  }, [uploading]); // f.reload is stable for the hook lifetime
  const verified = newestFirst((f.data?.images ?? []).filter((i) => i.verified && i.kind === "controller"));
  // Default image to send: the newest one from a stable release, never one older than the installed firmware.
  const picked = (d: FwDevice) => (verified.some((i) => i.id === pick[d.device_id]) ? pick[d.device_id] : defaultImageId(verified, stableTags, d.fw_version));
  const imageLabel = (i: FwImage) =>
    [i.version, stableTags?.has(i.release_tag) ? t("set.fw_rel_stable") : preTags.has(i.release_tag) ? t("set.fw_rel_prerelease") : ""]
      .filter(Boolean)
      .join(" · ");
  const remove = async (i: FwImage) => {
    if (!window.confirm(t("set.fw_delete_confirm", { version: i.version }))) return;
    try {
      await api.del(`firmware/${i.id}`);
      store.toast("ok", t("set.fw_deleted"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    f.reload();
    if (isAdmin) rel.reload();
  };
  const upload = async (file: File) => {
    try {
      await api.upload("POST", `firmware?notes=${encodeURIComponent(file.name)}`, file, "application/octet-stream");
      store.toast("ok", t("common.saved"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    f.reload();
  };
  const importRelease = async () => {
    setBusy(true);
    try {
      await api.post("firmware/import", { tag: chosen });
      store.toast("ok", t("set.fw_imported"));
      setManualTag("");
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    setBusy(false);
    f.reload();
    rel.reload();
  };
  const refreshReleases = async () => {
    setListBusy(true);
    try {
      rel.setData(await api.get<FwReleases>("firmware/releases?refresh=1"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    setListBusy(false);
  };
  const releaseLabel = (r: FwRelease) =>
    [r.tag, r.prerelease ? t("set.fw_rel_prerelease") : t("set.fw_rel_stable"), dateTime(r.published_at, lang), r.imported ? t("set.fw_rel_imported") : ""]
      .filter(Boolean)
      .join(" · ");
  const send = async (d: FwDevice) => {
    const imageId = picked(d);
    const img = verified.find((i) => i.id === imageId);
    if (!img || !window.confirm(t("set.fw_send_confirm", { device: d.name, version: img.version }))) return;
    const path = `devices/${encodeURIComponent(d.device_id)}/firmware`;
    try {
      try {
        await api.post(path, { image_id: img.id });
      } catch (e) {
        // The server compares with the version read from the controller just now; going back is confirmed separately.
        if (!(e instanceof ApiError) || e.code !== "downgrade_not_confirmed") throw e;
        if (!window.confirm(t("set.fw_downgrade_confirm", { device: d.name, from: String(e.body.from_version), version: img.version }))) return;
        await api.post(path, { image_id: img.id, allow_downgrade: true });
      }
      store.toast("ok", t("set.fw_send_started"));
    } catch (e) {
      store.toast("error", errorText(lang, e));
    }
    f.reload();
  };
  const jobText = (j: FwJob) => {
    const base = t(`set.fw_job_${j.state}` as Key, { version: j.version });
    if (j.state !== "failed") return base;
    const k = `err.${j.error}`;
    const e = t(k as Key);
    return `${base}: ${e === k ? j.error : e}`;
  };
  return (
    <div className="grid gap-4">
      <Alert kind="warn">{t("set.fw_ota_note")}</Alert>
      <LoadError q={f} />
      {isAdmin && (
        <Card>
          <CardHeader>
            <CardTitle className="text-base">{t("set.fw_import")}</CardTitle>
          </CardHeader>
          <CardContent className="grid gap-2">
            <p className="text-sm text-muted-foreground">{t("set.fw_import_help")}</p>
            {rel.data ? (
              <>
                <div className="flex flex-wrap items-end gap-2">
                  <div className="w-full min-w-0 sm:w-auto sm:max-w-md sm:flex-1">
                    <Field label={t("set.fw_release")}>
                      <Select value={chosen} onChange={(e) => setTag(e.target.value)} disabled={!releases.length}>
                        {releases.map((r) => (
                          <option key={r.tag} value={r.tag}>
                            {releaseLabel(r)}
                          </option>
                        ))}
                      </Select>
                    </Field>
                  </div>
                  <Button onClick={importRelease} disabled={busy || !chosen}>
                    <Download /> {t("set.fw_import_btn")}
                  </Button>
                  <Button variant="outline" size="icon" onClick={refreshReleases} disabled={listBusy} aria-label={t("set.fw_releases_refresh")} title={t("set.fw_releases_refresh")}>
                    <RefreshCw className={listBusy ? "animate-spin" : undefined} />
                  </Button>
                </div>
                {!releases.length && <p className="text-sm text-muted-foreground">{t("set.fw_releases_none")}</p>}
                {releases.some((r) => r.tag === chosen && r.prerelease) && <p className="text-sm text-muted-foreground">{t("set.fw_rel_prerelease_note")}</p>}
                <p className="text-xs text-muted-foreground">{t("set.fw_releases_source", { repo: rel.data.repo, time: dateTime(rel.data.fetched_at, lang) })}</p>
              </>
            ) : rel.error ? (
              <>
                <Alert kind="warn">
                  {t("set.fw_releases_failed")}: {errorText(lang, rel.error)}
                </Alert>
                <div className="flex flex-wrap items-end gap-2">
                  <div className="w-full min-w-0 sm:w-auto sm:max-w-xs sm:flex-1">
                    <Field label={t("set.fw_tag")}>
                      <Input value={manualTag} onChange={(e) => setManualTag(e.target.value)} placeholder="v0.4.1" maxLength={64} />
                    </Field>
                  </div>
                  <Button onClick={importRelease} disabled={busy || !/^v\d+\.\d+\.\d+/.test(chosen)}>
                    <Download /> {t("set.fw_import_btn")}
                  </Button>
                  <Button variant="outline" size="icon" onClick={refreshReleases} disabled={listBusy} aria-label={t("set.fw_releases_refresh")} title={t("set.fw_releases_refresh")}>
                    <RefreshCw className={listBusy ? "animate-spin" : undefined} />
                  </Button>
                </div>
              </>
            ) : (
              <p className="text-sm text-muted-foreground">{t("common.loading")}</p>
            )}
          </CardContent>
        </Card>
      )}
      <Card>
        <CardHeader>
          <div className="flex items-center gap-2">
            <CardTitle className="flex-1 text-base">{t("set.firmware")}</CardTitle>
            {isAdmin && (
              <>
                <input ref={ref} type="file" accept=".bin" className="hidden" onChange={(e) => e.target.files?.[0] && upload(e.target.files[0])} />
                <Button variant="outline" onClick={() => ref.current?.click()}>
                  <Upload /> {t("set.fw_upload")}
                </Button>
              </>
            )}
          </div>
        </CardHeader>
        <CardContent>
          <Table>
            <TBody>
              {(f.data?.images ?? []).map((i) => (
                <TR key={i.id}>
                  <TD className="whitespace-nowrap font-medium">{i.version}</TD>
                  <TD>
                    {i.verified ? <Badge variant="success">{t("set.fw_verified")}</Badge> : <Badge variant="muted">{t("set.fw_unverified")}</Badge>}
                  </TD>
                  {/* Phone width: version, status and delete only (the table would scroll the button away). */}
                  <TD className="hidden sm:table-cell">{i.kind || "—"}</TD>
                  <TD className="hidden font-mono text-xs sm:table-cell">{i.sha256.slice(0, 16)}…</TD>
                  <TD className="hidden sm:table-cell">{(i.size / 1024).toFixed(0)} KiB</TD>
                  <TD className="hidden sm:table-cell">{dateTime(i.uploaded_at, lang)}</TD>
                  <TD className="hidden text-xs text-muted-foreground sm:table-cell">{i.release_tag || i.notes}</TD>
                  {isAdmin && (
                    <TD className="w-10 text-right">
                      <Button
                        variant="ghost"
                        size="icon"
                        onClick={() => remove(i)}
                        disabled={Object.values(jobs).some((j) => j.state === "uploading" && j.image_id === i.id)}
                        aria-label={`${t("set.fw_delete")} ${i.version}`}
                        title={t("set.fw_delete")}
                      >
                        <Trash2 />
                      </Button>
                    </TD>
                  )}
                </TR>
              ))}
            </TBody>
          </Table>
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("set.fw_installed")}</CardTitle>
        </CardHeader>
        <CardContent className="grid gap-3 text-sm">
          {(f.data?.devices ?? []).map((d) => {
            const j = jobs[d.device_id];
            return (
              <div key={d.device_id} className="grid gap-1">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="min-w-0 flex-1 font-medium">{d.name}</span>
                  <span>{d.fw_version || "—"}</span>
                  <Badge variant="muted">proto {d.proto}</Badge>
                  {!!d.simulated && <Badge variant="warning">{t("common.simulator")}</Badge>}
                </div>
                {isAdmin && verified.length > 0 && (
                  <div className="flex flex-wrap items-center gap-2">
                    <Select
                      value={String(picked(d) ?? "")}
                      onChange={(e) => setPick({ ...pick, [d.device_id]: Number(e.target.value) })}
                      className="w-full sm:w-56"
                      aria-label={t("set.fw_image")}
                    >
                      {picked(d) === undefined && <option value="">{t("set.fw_no_newer")}</option>}
                      {verified.map((i) => (
                        <option key={i.id} value={i.id}>
                          {imageLabel(i)}
                        </option>
                      ))}
                    </Select>
                    <Button variant="outline" onClick={() => send(d)} disabled={j?.state === "uploading" || picked(d) === undefined}>
                      <Upload /> {t("set.fw_send")}
                    </Button>
                  </div>
                )}
                {j && <div className={j.state === "failed" ? "text-destructive" : "text-muted-foreground"}>{jobText(j)}</div>}
              </div>
            );
          })}
        </CardContent>
      </Card>
    </div>
  );
}

function Audit() {
  const { lang } = useT();
  const a = useApi<{ audit: { id: number; at: number; username: string; action: string; device_id: string; detail: string }[] }>("audit?limit=300");
  return (
    <Card>
      <CardContent className="pt-4">
        <LoadError q={a} />
        <Table>
          <TBody>
            {(a.data?.audit ?? []).map((x) => (
              <TR key={x.id}>
                <TD className="whitespace-nowrap">{dateTime(x.at, lang)}</TD>
                <TD>{x.username || "—"}</TD>
                <TD className="font-medium">{x.action}</TD>
                <TD>{x.device_id}</TD>
                <TD className="font-mono text-xs">{x.detail}</TD>
              </TR>
            ))}
          </TBody>
        </Table>
      </CardContent>
    </Card>
  );
}

function System() {
  const { t } = useT();
  const s = useApi<{ version: string; uptime_s: number; mqtt: { enabled: boolean; connected: boolean; host: string; port: number; base_topics: string[]; last_error: string; connects: number }; ws_clients: number; db_bytes: number; protocol: number; ota_available: boolean }>("system");
  const d = s.data;
  if (!d) return <Loading q={s} />;
  return (
    <Card>
      <CardContent className="pt-4 text-sm">
        <dl className="grid grid-cols-[auto_1fr] gap-x-4 gap-y-1">
          <dt className="text-muted-foreground">{t("set.server_version")}</dt>
          <dd>{d.version}</dd>
          <dt className="text-muted-foreground">{t("dev.proto")}</dt>
          <dd>{d.protocol}</dd>
          <dt className="text-muted-foreground">{t("set.mqtt")}</dt>
          <dd>
            {d.mqtt.enabled ? `${d.mqtt.host}:${d.mqtt.port} · ${d.mqtt.connected ? t("set.connected") : t("set.disconnected")} · ${d.mqtt.base_topics.join(", ")}` : t("set.disabled_mqtt")}
            {d.mqtt.last_error && <span className="text-destructive"> ({d.mqtt.last_error})</span>}
          </dd>
          <dt className="text-muted-foreground">Uptime</dt>
          <dd>{Math.round(d.uptime_s / 60)} min</dd>
          <dt className="text-muted-foreground">DB</dt>
          <dd>{(d.db_bytes / 1024).toFixed(0)} KiB</dd>
          <dt className="text-muted-foreground">WebSocket</dt>
          <dd>{d.ws_clients}</dd>
          <dt className="text-muted-foreground">OTA</dt>
          <dd>{d.ota_available ? "yes" : t("common.not_implemented")}</dd>
        </dl>
      </CardContent>
    </Card>
  );
}
