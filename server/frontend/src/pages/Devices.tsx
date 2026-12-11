import { Cpu, Plus, Radar } from "lucide-react";
import { useMemo, useState } from "react";
import { api } from "@/lib/api";
import { errorText } from "@/lib/commands";
import { relative } from "@/lib/format";
import { useT } from "@/lib/i18n";
import { Link } from "@/lib/router";
import { store, useStore } from "@/lib/store";
import type { Device } from "@/lib/types";
import { LinkBadge, ModeBadge, SimBadge } from "@/components/Badges";
import { EmptyState } from "@/components/Kit";
import { Alert } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Dialog } from "@/components/ui/dialog";
import { Field, Input } from "@/components/ui/input";
import { Table, TBody, TD, TH, THead, TR } from "@/components/ui/table";

export function DevicesPage() {
  const { t, lang } = useT();
  const devices = useStore((s) => s.devices);
  const user = useStore((s) => s.user);
  const [adopting, setAdopting] = useState<string | null>(null);
  const adopted = useMemo(() => [...devices.values()].filter((d) => d.adopted), [devices]);
  const discovered = useMemo(() => [...devices.values()].filter((d) => !d.adopted), [devices]);
  const isAdmin = user?.role === "admin";
  return (
    <div className="grid gap-4">
      <div className="flex flex-wrap items-center gap-2">
        <h1 className="flex-1 text-2xl font-bold md:text-[1.75rem]">{t("dev.title")}</h1>
        {isAdmin && (
          <Button onClick={() => setAdopting("")}>
            <Plus /> {t("dev.adopt")}
          </Button>
        )}
      </div>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("dev.adopted")}</CardTitle>
        </CardHeader>
        <CardContent>
          <Table>
            <THead>
              <TR>
                <TH>{t("common.name")}</TH>
                <TH>ID</TH>
                <TH>{t("common.status")}</TH>
                <TH>{t("dev.fw")}</TH>
                <TH>{t("dev.proto")}</TH>
                <TH>{t("dev.last_seen")}</TH>
              </TR>
            </THead>
            <TBody>
              {adopted.map((d) => (
                <TR key={d.device_id}>
                  <TD>
                    <Link to={`/devices/${d.device_id}`} className="font-medium text-primary hover:underline">
                      {d.name}
                    </Link>{" "}
                    <SimBadge d={d} />
                  </TD>
                  <TD className="font-mono text-xs">{d.device_id}</TD>
                  <TD className="flex flex-wrap gap-1">
                    <LinkBadge d={d} />
                    <ModeBadge mode={d.state?.mode} />
                  </TD>
                  <TD>{d.fw_version || "—"}</TD>
                  <TD>{d.proto}</TD>
                  <TD>{relative(d.last_seen, lang)}</TD>
                </TR>
              ))}
            </TBody>
          </Table>
          {adopted.length === 0 && <EmptyState icon={Cpu} title={t("common.none")} />}
        </CardContent>
      </Card>
      <Card>
        <CardHeader>
          <CardTitle className="text-base">{t("dev.discovered")}</CardTitle>
        </CardHeader>
        <CardContent className="grid gap-2">
          {discovered.map((d) => (
            <div key={d.device_id} className="flex flex-wrap items-center gap-2 rounded-lg border p-2 text-sm">
              <span className="font-mono">{d.device_id}</span>
              <SimBadge d={d} />
              <LinkBadge d={d} />
              <span className="text-muted-foreground">
                {d.fw_version} · {t("dev.proto")} {d.proto} · {d.base_topic}
              </span>
              <span className="flex-1" />
              {isAdmin && (
                <Button size="sm" variant="outline" onClick={() => setAdopting(d.device_id)}>
                  {t("dev.adopt")}
                </Button>
              )}
            </div>
          ))}
          {discovered.length === 0 && <EmptyState icon={Radar} title={t("common.none")} className="py-3" />}
        </CardContent>
      </Card>
      <Dialog open={adopting !== null} onClose={() => setAdopting(null)} title={t("dev.adopt")}>
        {adopting !== null && <AdoptForm initialId={adopting} known={devices} onDone={() => setAdopting(null)} errText={(e) => errorText(lang, e)} />}
      </Dialog>
    </div>
  );
}

function AdoptForm({ initialId, known, onDone, errText }: { initialId: string; known: ReadonlyMap<string, Device>; onDone: () => void; errText: (e: unknown) => string }) {
  const { t } = useT();
  const [id, setId] = useState(initialId);
  const [name, setName] = useState(() => {
    const n = known.get(initialId)?.name;
    return n && n !== initialId ? n : "";
  });
  const [url, setUrl] = useState("");
  const [token, setToken] = useState("");
  const [err, setErr] = useState("");
  const [busy, setBusy] = useState(false);
  const submit = async (e: React.FormEvent) => {
    e.preventDefault();
    setBusy(true);
    setErr("");
    try {
      const r = await api.post<{ device: Device }>(`devices/${id.trim()}/adopt`, { name, rest_url: url.trim(), api_token: token.trim() });
      store.upsertDevice(r.device);
      store.toast("ok", `${r.device.name}: ${t("common.saved")}`);
      onDone();
    } catch (e2) {
      setErr(errText(e2));
    } finally {
      setBusy(false);
    }
  };
  return (
    <form onSubmit={submit} className="grid gap-3">
      <Alert>{t("dev.adopt_hint")}</Alert>
      <Field label="ID (gc-…)">
        <Input value={id} onChange={(e) => setId(e.target.value)} pattern="gc-[0-9a-z]{2,16}" required />
      </Field>
      <Field label={t("common.name")}>
        <Input value={name} onChange={(e) => setName(e.target.value)} maxLength={48} />
      </Field>
      <Field label={t("dev.rest_url")}>
        <Input value={url} onChange={(e) => setUrl(e.target.value)} placeholder="http://192.168.1.50" />
      </Field>
      <Field label={t("dev.api_token")} hint={t("dev.mqtt_only")}>
        <Input value={token} onChange={(e) => setToken(e.target.value)} type="password" autoComplete="off" placeholder="gct_…" />
      </Field>
      {err && <Alert kind="error">{err}</Alert>}
      <div className="flex justify-end gap-2">
        <Button variant="outline" onClick={onDone}>
          {t("common.cancel")}
        </Button>
        <Button type="submit" disabled={busy}>
          {t("dev.adopt")}
        </Button>
      </div>
    </form>
  );
}
