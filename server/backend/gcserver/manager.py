"""Device registry, live state, link status, commands with acknowledgements and synchronisation of configuration,
history and alarms (docs/PROTOCOL.md). The controller is the source of truth; nothing here can bypass its
safety rules: every action is a request through the controller's own command queue."""
from __future__ import annotations

import asyncio
import json
import logging
import time
from collections import deque
from dataclasses import dataclass, field
from typing import Any, Callable, Coroutine, Iterable

import httpx

from . import firmware, sensors
from . import protocol as P
from .db import Database, now
from .hub import Hub
from .mqtt_link import NotSent
from .rest_client import DeviceNoAnswer, DeviceRest, DeviceUnreachable
from .settings import Settings

log = logging.getLogger("gcserver.manager")

MAX_DISCOVERED = 64          # unadopted devices remembered (bounds DB growth from a noisy broker)
MAX_DEVICE_ALARMS = 64       # alarms taken from one status document (each new one notifies)
UTC_MIN = 1577836800         # 2020-01-01 .. 2100-01-01: controller timestamps outside are treated as unknown
UTC_MAX = 4102444800         # (a clock running ahead keeps its data; absurd values cannot break statistics)
STALE_IDLE_S = 150.0         # state topic: 60 s idle period + margin
STALE_ACTIVE_S = 10.0        # state topic: 1 s while watering + margin
SENSOR_STALE_S = 30.0         # live sensor readings older than this are not shown as current
HISTORY_PAGE = 100
HISTORY_MAX_PAGES = 200      # per sync run
DRAFT_RETRY_S = 30
DRAFT_MAX_ATTEMPTS = 20
# Sections that only the controller's own panel may change (kSessionOnlySections in components/gc_core/src/api.cpp): a
# token must send them back unchanged.
LOCAL_SECTIONS = ("inputs", "master", "limits", "network", "mqtt", "power_loss", "rain", "rs485", "flow")
EXPLAIN_SYNC_S = 20.0         # history is read this often while it may explain something (update on trial, divergence)
LOOP_RETRY_S = 5.0            # pause of a background loop after an error (e.g. disk full)


@dataclass
class Runtime:
    device_id: str
    base_topic: str = ""
    meta: dict = field(default_factory=dict)
    state: dict = field(default_factory=dict)
    state_source: str = ""
    state_at: float = 0.0               # monotonic, any source
    mqtt_state_at: float = 0.0          # monotonic, B/state only
    zones: dict[int, dict] = field(default_factory=dict)
    programs: dict[int, dict] = field(default_factory=dict)
    availability: str | None = None     # MQTT birth/LWT
    rest_ok: bool | None = None         # last REST call outcome (None = never tried / not configured)
    rest_at: float = 0.0
    rest_ok_at: float = 0.0             # monotonic, last successful REST call
    rest_error: str = ""
    rest_inflight: bool = False
    stream_seq: int = 0                 # last seq seen on B/event in this boot
    boot_id: str = ""
    old_boots: deque[str] = field(default_factory=lambda: deque(maxlen=16))  # random per start: these never come back
    expected: dict | None = None
    last_status: str = "unknown"
    sync_requested: bool = False
    alarms: list[dict] = field(default_factory=list)
    sensors: dict[int, dict] = field(default_factory=dict)  # last GET status
    sensors_at: float = 0.0             # monotonic


class Manager:
    def __init__(self, settings: Settings, db: Database, hub: Hub,
                 rest_transport: httpx.AsyncBaseTransport | None = None):
        self.s = settings
        self.db = db
        self.hub = hub
        self.rest_transport = rest_transport
        self.mqtt = None  # MqttLink, set by the app
        self.rt: dict[str, Runtime] = {}
        self._rest: dict[str, DeviceRest] = {}
        self._pending: dict[str, tuple[str, asyncio.Future[str]]] = {}  # request_id -> (device_id, future)
        self._pending_stop: dict[str, list[asyncio.Future[str]]] = {}
        self._sync_locks: dict[str, asyncio.Lock] = {}
        self._foreign_base_logged: set[tuple[str, str]] = set()
        self._tasks: set[asyncio.Task] = set()
        self._loops: list[asyncio.Task] = []
        self._loop_errors: set[str] = set()  # background loops whose last pass failed
        self._last_sync: dict[str, float] = {}
        self._last_prune = 0.0
        self.notifier = None  # notify.Notifier, set by the app
        self.fw_jobs: dict[str, dict] = {}  # device_id -> last firmware update job (firmware.upload)
        self.fw_checking: set[str] = set()  # devices whose update is being checked before the upload
        self.fw_boot: dict[str, str] = {}   # device_id -> boot_id before the update
        self._draft_locks: dict[str, asyncio.Lock] = {}
        self.loop: asyncio.AbstractEventLoop | None = None
        for r in db.q("SELECT device_id, base_topic, boot_id FROM devices"):
            self.rt[r["device_id"]] = Runtime(r["device_id"], r["base_topic"], boot_id=r["boot_id"])

    # ---- lifecycle -------------------------------------------------------------------------------------------
    async def start(self) -> None:
        self.loop = asyncio.get_running_loop()
        self.hub.loop = self.loop
        self._loops = [asyncio.create_task(self._forever("rest-loop", 1.0, self._rest_step), name="rest-loop"),
                       asyncio.create_task(self._forever("watch-loop", 2.0, self._watch_step), name="watch-loop")]
        for dev in self.adopted_ids():
            self.request_sync(dev, "startup")

    async def _forever(self, name: str, period_s: float, step: Callable[[], None]) -> None:
        """Runs `step` every period_s. An error (a full disk, a locked database) is logged and retried: supervision and
        polling must never end silently while the server keeps running."""
        while True:
            await asyncio.sleep(LOOP_RETRY_S if name in self._loop_errors else period_s)
            try:
                step()
                self._loop_errors.discard(name)
            except Exception:
                if name not in self._loop_errors:  # once per series of errors, not every few seconds
                    log.exception("%s failed, retrying every %.0f s", name, LOOP_RETRY_S)
                self._loop_errors.add(name)

    def background_ok(self) -> bool:
        return not self._loop_errors and not any(t.done() for t in self._loops)

    async def stop(self) -> None:
        for t in self._loops:
            t.cancel()
        for t in list(self._tasks):
            t.cancel()
        await asyncio.gather(*self._loops, *self._tasks, return_exceptions=True)
        for c in self._rest.values():
            await c.close()
        self._rest.clear()

    def spawn(self, coro, name: str = "") -> asyncio.Task | None:
        try:
            asyncio.get_running_loop()
        except RuntimeError:
            # Called from a worker thread: schedule on the event loop (never run a second loop).
            if self.loop is None:
                coro.close()
                return None
            self.loop.call_soon_threadsafe(lambda: self.spawn(coro, name))
            return None
        t = asyncio.create_task(coro, name=name or None)
        self._tasks.add(t)
        t.add_done_callback(self._tasks.discard)
        return t

    # ---- registry --------------------------------------------------------------------------------------------
    def device_row(self, device_id: str):
        return self.db.one("SELECT * FROM devices WHERE device_id=?", (device_id,))

    def adopted_ids(self) -> list[str]:
        return [r["device_id"] for r in self.db.q("SELECT device_id FROM devices WHERE adopted=1")]

    def _discover(self, device_id: str, base: str) -> Runtime | None:
        rt = self.rt.get(device_id)
        if rt:
            if base and rt.base_topic != base:
                row = self.device_row(device_id) if rt.base_topic else None  # first base seen is taken
                if row is not None and row["adopted"]:
                    # Pinned at adoption: a message for this id under another base topic (several bases configured,
                    # or a second broker namespace) must neither redirect commands nor replace the state (B-6).
                    if (device_id, base) not in self._foreign_base_logged:
                        self._foreign_base_logged.add((device_id, base))
                        log.warning("ignoring %s/%s: adopted controller uses base topic %s", base, device_id,
                                    rt.base_topic)
                    return None
                rt.base_topic = base
                self.db.x("UPDATE devices SET base_topic=? WHERE device_id=?", (base, device_id))
            return rt
        n = self.db.one("SELECT COUNT(*) AS n FROM devices WHERE adopted=0")["n"]
        if n >= MAX_DISCOVERED:
            return None
        self.db.x("INSERT OR IGNORE INTO devices(device_id,name,base_topic,first_seen,last_seen) VALUES(?,?,?,?,?)",
                  (device_id, device_id, base, now(), now()))
        rt = Runtime(device_id, base)
        self.rt[device_id] = rt
        self.publish_device(device_id)
        return rt

    def rest_client(self, device_id: str) -> DeviceRest | None:
        row = self.device_row(device_id)
        if not row or not row["adopted"] or not row["rest_url"] or not row["api_token"]:
            return None
        c = self._rest.get(device_id)
        if c is None or c.base != row["rest_url"].rstrip("/") + "/api/v1/" or c.token != row["api_token"]:
            if c is not None:
                self.spawn(c.close())
            c = DeviceRest(row["rest_url"], row["api_token"], self.rest_transport)
            self._rest[device_id] = c
        return c

    async def adopt(self, device_id: str, name: str, rest_url: str, api_token: str, user: dict | None) -> dict:
        """Bind a controller to this server. With REST, the identity is verified: GET info must report the
        same device id (a token for one controller can never be attached to another one)."""
        if not P.DEVICE_ID_RE.match(device_id):
            return {"error": "invalid_device_id"}
        info: dict = {}
        if rest_url:
            probe = DeviceRest(rest_url, api_token, self.rest_transport)
            try:
                r = await probe.get("info", auth=False)
                if not r.ok:
                    return {"error": "device_info_failed", "status": r.status}
                info = r.body
                dev = info.get("device", {}) if isinstance(info.get("device"), dict) else {}
                if dev.get("id") != device_id:
                    return {"error": "device_id_mismatch", "reported": str(dev.get("id", ""))[:32]}
                if api_token:
                    a = await probe.get("status")
                    if a.status == 401:
                        return {"error": "token_rejected"}
                    if not a.ok:
                        return {"error": "device_status_failed", "status": a.status}
            except (DeviceUnreachable, DeviceNoAnswer) as e:
                return {"error": "device_unreachable", "detail": str(e)}
            finally:
                await probe.close()
        row = self.device_row(device_id)
        if row is None:
            self.db.x("INSERT INTO devices(device_id,name,first_seen,last_seen) VALUES(?,?,?,?)",
                      (device_id, name or device_id, now(), now()))
            self.rt.setdefault(device_id, Runtime(device_id))
        dev = info.get("device", {}) if isinstance(info.get("device"), dict) else {}
        self.db.x("""UPDATE devices SET adopted=1, name=?, rest_url=?, api_token=?,
                     proto=MAX(proto, ?), simulated=CASE WHEN ? THEN 1 ELSE simulated END,
                     fw_version=CASE WHEN ?<>'' THEN ? ELSE fw_version END WHERE device_id=?""",
                  (name or (row["name"] if row else "") or device_id, rest_url, api_token, _int(info.get("proto")) or 0,
                   bool(dev.get("simulated")), str(dev.get("fw_version", ""))[:32],
                   str(dev.get("fw_version", ""))[:32], device_id))
        self.db.audit("device_adopt", user, device_id, rest_url)
        self.request_sync(device_id, "adopted")
        self.publish_device(device_id)
        return {"ok": True, "device": self.summary(device_id)}

    def publish_device(self, device_id: str) -> None:
        """Live update of one controller; nothing for one that was removed meanwhile (it would come back as a ghost)."""
        if self.device_row(device_id) is not None:
            self.hub.publish("device", self.summary(device_id))

    def forget(self, device_id: str, user: dict | None) -> None:
        # First the work in progress: an answer that is still on its way would store data of a controller nobody has.
        for t in list(self._tasks):
            if t.get_name() in (f"sync-{device_id}", f"poll-{device_id}"):
                t.cancel()
        self._sync_locks.pop(device_id, None)
        self.db.x("DELETE FROM devices WHERE device_id=?", (device_id,))
        self.db.x("DELETE FROM events WHERE device_id=?", (device_id,))
        self.db.x("DELETE FROM runs WHERE device_id=?", (device_id,))
        self.db.x("DELETE FROM alarms WHERE device_id=?", (device_id,))
        self.db.x("DELETE FROM history_gaps WHERE device_id=?", (device_id,))
        sensors.forget(self.db, device_id)
        self.rt.pop(device_id, None)
        self._last_sync.pop(device_id, None)
        c = self._rest.pop(device_id, None)
        if c:
            self.spawn(c.close())
        self.db.audit("device_forget", user, device_id)
        self.hub.publish("device_removed", {"device_id": device_id})

    # ---- link status -----------------------------------------------------------------------------------------
    def mqtt_channel(self, rt: Runtime) -> str:
        if self.mqtt is None or rt.availability is None:
            return "unused"
        if not self.mqtt.connected:
            return "down"
        if rt.availability != "online":
            return "down"
        watering = rt.state.get("phase") in ("preopen", "watering", "gap", "postclose")
        limit = STALE_ACTIVE_S if watering and rt.state_source == "mqtt" else STALE_IDLE_S
        if not rt.mqtt_state_at:
            return "down"
        return "up" if time.monotonic() - rt.mqtt_state_at <= limit else "down"

    def rest_channel(self, device_id: str, rt: Runtime) -> str:
        row = self.device_row(device_id)
        if not row or not row["adopted"] or not row["rest_url"] or not row["api_token"]:
            return "unused"
        if rt.rest_ok is None:
            return "unused" if not rt.rest_at else "down"
        # One lost answer is no outage: down only without any success for rest_offline_s.
        if rt.rest_ok or (rt.rest_ok_at and time.monotonic() - rt.rest_ok_at <= self.s.rest_offline_s):
            return "up"
        return "down"

    def link(self, device_id: str) -> dict:
        rt = self.rt.get(device_id) or Runtime(device_id)
        m, r = self.mqtt_channel(rt), self.rest_channel(device_id, rt)
        chans = [m, r]
        if all(c == "unused" for c in chans):
            st = "unknown"
        elif "up" in chans:
            st = "degraded" if "down" in chans else "online"
        else:
            st = "offline"
        return {"status": st, "mqtt": m, "rest": r, "rest_error": rt.rest_error,
                "state_age_s": round(time.monotonic() - rt.state_at, 1) if rt.state_at else None}

    # ---- summaries -------------------------------------------------------------------------------------------
    def zone_names(self, device_id: str) -> dict[int, dict]:
        row = self.device_row(device_id)
        out: dict[int, dict] = {}
        if row and row["reported_config"]:
            try:
                cfg = json.loads(row["reported_config"])
                for z in cfg.get("zones", []):
                    out[int(z["id"])] = {"name": z.get("name", ""), "max_s": z.get("max_s"),
                                         "default_s": z.get("default_s"), "enabled": z.get("enabled", True),
                                         "type": z.get("type", "")}
            except (ValueError, KeyError, TypeError):
                pass
        return out

    def sensor_views(self, row, rt: Runtime) -> list[dict]:
        """Sensors of the reported configuration with their live reading. Without a fresh reading the state is `no_link`:
        an old value is never shown as the current one. `zones` are the zones the sensor is assigned to; the zone that
        was watering when a value was measured is in the history."""
        listed: dict[int, dict] = {sid: {k: r[k] for k in ("name", "type", "unit", "decimals")} | {"zones": []}
                                   for sid, r in rt.sensors.items()}
        if row and row["reported_config"]:
            try:
                cfg = json.loads(row["reported_config"])
                inv = json.loads(row["reported_inventory"] or "{}")
                places = {t.get("type"): t.get("decimals", 2) for t in inv.get("sensor_types") or []}
                zones = {z["id"]: str(z.get("name", "")) for z in cfg.get("zones", [])}
                for s in cfg.get("sensors", []):
                    if not s.get("enabled", True):
                        continue
                    kind = str(s.get("type", "pressure"))
                    listed[int(s["id"])] = {
                        "name": str(s.get("name", "")), "type": kind, "unit": sensors.config_unit({**s, "type": kind}),
                        "decimals": s.get("decimals", places.get(kind, 2)),
                        "zones": [{"id": z, "name": zones.get(z, "")} for z in s.get("zones", [])]}
            except (ValueError, KeyError, TypeError, AttributeError):
                pass
        fresh = rt.sensors_at and time.monotonic() - rt.sensors_at <= SENSOR_STALE_S
        out = []
        for sid, s in sorted(listed.items()):
            r = rt.sensors.get(sid)
            # Right after a change of type or unit the last reading may still belong to the old one.
            if r and (r["type"], r["unit"]) != (s["type"], s["unit"]):
                r = None
            live = r if fresh else None
            at = None
            if r and r["age_ms"] is not None:
                at = round(time.time() - (time.monotonic() - rt.sensors_at) - r["age_ms"] / 1000)
            out.append({"id": sid, "name": s["name"], "state": live["state"] if live else "no_link",
                        "mbar": live["stored"] if live and s["type"] == "pressure" else None,
                        "type": s["type"], "unit": s["unit"], "decimals": s["decimals"], "zones": s["zones"],
                        "quality": live["quality"] if live else "none", "value": live["value"] if live else None,
                        "current_ua": live["current_ua"] if live else None, "alarm": r["alarm"] if r else None, "at": at})
        return out

    def summary(self, device_id: str) -> dict:
        row = self.device_row(device_id)
        rt = self.rt.get(device_id) or Runtime(device_id)
        names = self.zone_names(device_id)
        zones = []
        for zid in sorted(set(names) | set(rt.zones)):
            z = dict(rt.zones.get(zid, {}))
            z.update({"id": zid, **names.get(zid, {})})
            zones.append(z)
        programs = [{"id": pid, **p} for pid, p in sorted(rt.programs.items())]
        draft = self.db.one("SELECT status, base_revision FROM config_drafts WHERE device_id=?", (device_id,))
        d = {
            "device_id": device_id,
            "name": row["name"] if row else device_id,
            "adopted": bool(row["adopted"]) if row else False,
            "simulated": bool(row["simulated"]) if row else bool(rt.meta.get("simulated")),
            "proto": row["proto"] if row else 0,
            "fw_version": row["fw_version"] if row else "",
            "base_topic": rt.base_topic,
            "rest_configured": bool(row and row["rest_url"] and row["api_token"]),
            "rest_url": row["rest_url"] if row else "",
            "boot_id": rt.boot_id,
            "hw_status": rt.meta.get("hw_status", ""),
            "hil_report": rt.meta.get("hil_report", ""),
            "link": self.link(device_id),
            "state": {**rt.state, "source": rt.state_source} if rt.state else None,
            "zones": zones,
            "programs": programs,
            "alarms": rt.alarms,
            "sensors": self.sensor_views(row, rt),
            "expected": rt.expected,
            "divergence": self.divergence(rt),
            "config": {"reported_revision": row["reported_revision"] if row else None,
                       "draft": dict(draft) if draft else None},
            "synced_seq": row["synced_seq"] if row else 0,
            "last_seen": row["last_seen"] if row else None,
        }
        return d

    def divergence(self, rt: Runtime) -> str | None:
        """Expected (from an acknowledged command) vs. reported state; shown, never auto-corrected."""
        e = rt.expected
        if not e or not rt.state:
            return None
        t = time.time()
        if t > e["until"]:
            rt.expected = None
            return None
        if t - e["since"] < 4:
            return None
        if rt.state.get("zone_id") == e["zone_id"] and rt.state.get("phase") in ("preopen", "watering", "gap"):
            return None
        return "expected_running_not_reported"

    def all_summaries(self) -> list[dict]:
        return [self.summary(r["device_id"]) for r in self.db.q("SELECT device_id FROM devices ORDER BY adopted DESC, name")]

    # ---- MQTT ingestion --------------------------------------------------------------------------------------
    async def on_mqtt(self, topic: str, payload: bytes, retain: bool) -> None:
        t = P.parse_topic(topic, self.s.base_topics)
        if t is None:
            return
        if t.kind == "availability":
            rt = self._discover(t.device_id, t.base)
            if rt is None:
                return
            v = payload.decode("utf-8", "replace").strip()
            if v in ("online", "offline"):
                prev = rt.availability
                rt.availability = v
                self._touch(t.device_id)
                if v == "online" and prev != "online":
                    self.request_sync(t.device_id, "mqtt_online")
                self.publish_device(t.device_id)
            return
        if not payload and t.kind in ("zone_state", "program_state"):  # the controller cleared a removed zone or program
            if (known := self.rt.get(t.device_id)) and known.base_topic == t.base:
                (known.zones if t.kind == "zone_state" else known.programs).pop(t.object_id, None)
                self.publish_device(t.device_id)
            return
        obj = P.parse_json_object(payload)
        if obj is None:
            return
        rt = self._discover(t.device_id, t.base)
        if rt is None:
            return
        if t.kind == "meta":
            await self._on_meta(t.device_id, rt, obj, retain)
        elif t.kind == "state":
            rt.state = _clean_state(obj)
            rt.state_source = "mqtt"
            rt.state_at = time.monotonic()
            rt.mqtt_state_at = rt.state_at
            self._touch(t.device_id)
            row = self.device_row(t.device_id)
            rev = obj.get("revision")
            if row and row["adopted"] and isinstance(rev, int) and rev != row["reported_revision"]:
                self.request_sync(t.device_id, "revision")
            self._check_alarm_count(t.device_id, rt)
            self.publish_device(t.device_id)
        elif t.kind == "zone_state":
            rt.zones[t.object_id] = {k: obj[k] for k in ("active", "output_state", "remaining_s", "manual_duration_s")
                                     if k in obj}
            self.publish_device(t.device_id)
        elif t.kind == "program_state":
            rt.programs[t.object_id] = {k: obj[k] for k in ("running", "next_run") if k in obj}
            self.publish_device(t.device_id)
        elif t.kind == "event":
            await self._on_event(t.device_id, rt, obj)
        elif t.kind == "cmd_result":
            self._on_cmd_result(t.device_id, obj)

    def _touch(self, device_id: str) -> None:
        self.db.x("UPDATE devices SET last_seen=? WHERE device_id=?", (now(), device_id))

    async def _on_meta(self, device_id: str, rt: Runtime, m: dict, retain: bool) -> None:
        if m.get("device_id") not in (None, device_id):
            return  # topic/body mismatch: ignore
        rt.meta = {k: m[k] for k in ("proto", "fw_version", "build", "board", "simulated", "hw_status", "hil_report", "boot_id",
                                     "config_revision", "history_last_seq", "time_valid", "caps") if k in m}
        proto = m.get("proto") if isinstance(m.get("proto"), int) else 0
        self.db.x("UPDATE devices SET proto=?, fw_version=?, simulated=?, last_seen=? WHERE device_id=?",
                  (proto, str(m.get("fw_version", ""))[:32], 1 if m.get("simulated") else 0, now(), device_id))
        # A retained meta may be older than the last restart (MQTT switched off on the controller since then). With REST
        # the controller itself tells which boot is running.
        if not (retain and rt.boot_id and self.rest_client(device_id) is not None):
            self._see_boot(device_id, rt, str(m.get("boot_id", ""))[:16])
        row = self.device_row(device_id)
        if row and row["adopted"]:
            if m.get("config_revision") != row["reported_revision"] or \
                    int(m.get("history_last_seq", 0) or 0) > row["synced_seq"]:
                self.request_sync(device_id, "meta")
        self.publish_device(device_id)

    def _see_boot(self, device_id: str, rt: Runtime, boot: str) -> None:
        if not boot or boot == rt.boot_id or boot in rt.old_boots:  # a late answer from before the restart
            return
        if rt.boot_id:
            rt.old_boots.append(rt.boot_id)
            self._on_reboot(device_id, rt)
        rt.boot_id = boot
        self.db.x("UPDATE devices SET boot_id=? WHERE device_id=?", (boot, device_id))

    def _on_reboot(self, device_id: str, rt: Runtime) -> None:
        """New boot_id: the controller restarted (always disarmed, outputs OFF - ADR-013)."""
        # The controller keeps its alarms in RAM and numbers them from 1 again: whatever it reports from now on is new.
        self.write_alarms("UPDATE alarms SET active=0, cleared_at=? WHERE device_id=? AND source='device' AND cleared_at IS NULL",
                  (now(), device_id))
        rt.expected = None
        rt.stream_seq = 0
        rt.zones.clear()
        rt.programs.clear()
        self.notify("info", "device_restarted", device_id, "")
        self.request_sync(device_id, "reboot")

    async def _on_event(self, device_id: str, rt: Runtime, e: dict) -> None:
        row = self.device_row(device_id)
        if not row or not row["adopted"]:
            return
        seq = e.get("seq")
        if not isinstance(seq, int) or seq < 1:
            return
        self._see_boot(device_id, rt, str(e.get("boot_id", ""))[:16])
        if rt.stream_seq and seq > rt.stream_seq + 1:
            self.request_sync(device_id, "event_gap")
        rt.stream_seq = max(rt.stream_seq, seq)
        inserted = self.store_events(device_id, row["history_epoch"], [e])
        self._on_stored_event(device_id, rt, e)
        if inserted:
            self.hub.publish("event", {"device_id": device_id, **_event_out(e)})
            if e.get("type") in ("alarm_raised", "alarm_cleared", "alarm_acked"):
                self.request_sync(device_id, "alarm_event")
        if not rt.sync_requested and row["synced_seq"] and seq == row["synced_seq"] + 1 and inserted:
            # Contiguous with the REST view: advance the sync point without a round trip.
            self.db.x("UPDATE devices SET synced_seq=? WHERE device_id=? AND synced_seq=?", (seq, device_id, seq - 1))

    def _on_stored_event(self, device_id: str, rt: Runtime, e: dict) -> None:
        """Events that explain or end something the server waits for."""
        self._fw_trial(device_id, rt.boot_id, "", e)
        x = rt.expected
        if x and (e.get("type") == "stop_all" or (e.get("type") == "zone_stopped" and e.get("zone_id") == x["zone_id"])):
            utc = _utc(e.get("utc"))
            if utc is None or utc >= x["since"] - 2:  # not the end of an earlier run
                rt.expected = None

    def _fw_trial(self, device_id: str, boot_id: str, fw_version: str, event: dict | None = None) -> None:
        job = self.fw_jobs.get(device_id)
        res = firmware.trial_result(job, self.fw_boot.get(device_id, ""), boot_id, fw_version, event)
        if job is not None and res is not None:
            self._end_fw_job(device_id, job, res)

    def _end_fw_job(self, device_id: str, job: dict, res: str) -> None:
        job.update(state="failed" if res else "done", error=res, finished=int(time.time()))
        self.db.audit(res or "firmware_confirmed", None, device_id, job["version"])
        if res:
            self.notify("warning", res, device_id, job["version"])
        self.hub.publish("firmware_job", {"device_id": device_id, **job})

    def _on_cmd_result(self, device_id: str, r: dict) -> None:
        rid = r.get("request_id")
        res = str(r.get("result", ""))[:40]
        if isinstance(rid, str) and rid in self._pending:
            target, f = self._pending[rid]
            if target != device_id:  # a result for this request may only come from the addressed controller (B-6)
                log.warning("cmd_result for %s from %s ignored (sent to %s)", rid, device_id, target)
                return
            del self._pending[rid]
            if not f.done():
                f.set_result(res)
            return
        if r.get("command") == "stop" and not rid:
            lst = self._pending_stop.get(device_id) or []
            while lst:
                f = lst.pop(0)
                if not f.done():
                    f.set_result(res)
                    break

    def _check_alarm_count(self, device_id: str, rt: Runtime) -> None:
        n = rt.state.get("alarms")
        if isinstance(n, int) and n != len([a for a in rt.alarms if a.get("source") == "device"]):
            self.request_sync(device_id, "alarm_count")

    # ---- events, runs ---------------------------------------------------------------------------------------
    def store_events(self, device_id: str, epoch: int, events: list[dict]) -> int:
        n = 0
        with self.db.tx() as c:
            for e in events:
                seq = e.get("seq")
                if not isinstance(seq, int) or seq < 1:
                    continue
                utc = _utc(e.get("utc"))
                cur = c.execute(
                    """INSERT OR IGNORE INTO events(device_id,epoch,seq,utc,boot_id,type,origin,zone_id,program_id,
                       value,code,detail,received_at) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)""",
                    (device_id, epoch, seq, utc, str(e.get("boot_id", ""))[:16], str(e.get("type", ""))[:32],
                     str(e.get("origin", ""))[:16], _int(e.get("zone_id")), _int(e.get("program_id")),
                     _int(e.get("value")), str(e.get("code", ""))[:64], str(e.get("detail", ""))[:128], now()))
                if cur.rowcount:
                    n += 1
                    if e.get("type") == "zone_stopped" and _int(e.get("zone_id")):
                        planned = c.execute(
                            """SELECT value FROM events WHERE device_id=? AND epoch=? AND seq<? AND type='zone_started'
                               AND zone_id=? ORDER BY seq DESC LIMIT 1""",
                            (device_id, epoch, seq, e.get("zone_id"))).fetchone()
                        actual = _int(e.get("value")) or 0
                        c.execute("""INSERT OR IGNORE INTO runs(device_id,epoch,stop_seq,zone_id,program_id,origin,
                                     started_utc,ended_utc,planned_s,actual_s,reason) VALUES(?,?,?,?,?,?,?,?,?,?,?)""",
                                  (device_id, epoch, seq, e.get("zone_id"), _int(e.get("program_id")) or None,
                                   str(e.get("origin", ""))[:16], utc - actual if utc else None, utc,
                                   planned["value"] if planned else None, actual, str(e.get("code", ""))[:64]))
        return n

    # ---- synchronisation -------------------------------------------------------------------------------------
    def request_sync(self, device_id: str, reason: str) -> None:
        rt = self.rt.get(device_id)
        if rt is None:
            return
        rt.sync_requested = True
        lock = self._sync_locks.setdefault(device_id, asyncio.Lock())
        if not lock.locked():
            self.spawn(self._sync(device_id, reason), f"sync-{device_id}")

    async def _sync(self, device_id: str, reason: str) -> None:
        lock = self._sync_locks.setdefault(device_id, asyncio.Lock())
        async with lock:
            rt = self.rt.get(device_id)
            while rt is not None and rt.sync_requested:
                rt.sync_requested = False
                rest = self.rest_client(device_id)
                if rest is None:
                    return
                try:
                    await self.sync_history(device_id, rest)
                    await self.sync_config(device_id, rest)
                    await self.sync_alarms(device_id, rest)
                    self._rest_result(rt, True, "")
                except (DeviceUnreachable, DeviceNoAnswer) as e:
                    self._rest_result(rt, False, str(e))
                    return
                except Exception:
                    log.exception("sync %s failed (%s)", device_id, reason)
                    return
                await self.retry_draft(device_id)
                self.publish_device(device_id)

    def _rest_result(self, rt: Runtime, ok: bool, err: str) -> None:
        rt.rest_ok = ok
        rt.rest_at = time.monotonic()
        if ok:
            rt.rest_ok_at = rt.rest_at
        rt.rest_error = "" if ok else err[:120]

    async def sync_history(self, device_id: str, rest: DeviceRest) -> None:
        for _ in range(HISTORY_MAX_PAGES):
            row = self.device_row(device_id)
            if row is None:
                return
            synced, epoch = row["synced_seq"], row["history_epoch"]
            r = await rest.get(f"history?since={synced}&limit={HISTORY_PAGE}")
            if r.status == 401:
                raise DeviceUnreachable("token_rejected")
            if not r.ok:
                return
            last_seq = r.body.get("last_seq")
            events = [e for e in r.body.get("events", []) if isinstance(e, dict) and isinstance(e.get("seq"), int)]
            if isinstance(last_seq, int) and last_seq < synced:
                # The controller's history restarted (flash erased): archive under a new epoch.
                self.db.x("UPDATE devices SET history_epoch=history_epoch+1, synced_seq=0 WHERE device_id=?",
                          (device_id,))
                self.db.x("""INSERT OR IGNORE INTO history_gaps(device_id,epoch,after_seq,before_seq,reason,detected_at)
                             VALUES(?,?,?,?,?,?)""", (device_id, epoch, synced, 0, "history_reset", now()))
                continue
            if not events:
                return
            # Every hole is recorded, also inside a page (reboot jump, flash queue drops) - audit A-7.
            prev = synced
            for e in events:
                if prev and e["seq"] > prev + 1:
                    self.db.x("""INSERT OR IGNORE INTO history_gaps(device_id,epoch,after_seq,before_seq,reason,
                                 detected_at) VALUES(?,?,?,?,?,?)""", (device_id, epoch, prev, e["seq"], "seq_gap", now()))
                prev = max(prev, e["seq"])
            self.store_events(device_id, epoch, events)
            if rt := self.rt.get(device_id):
                for e in events:
                    self._on_stored_event(device_id, rt, e)
            self.db.x("UPDATE devices SET synced_seq=MAX(synced_seq, ?) WHERE device_id=?", (events[-1]["seq"], device_id))
            if len(events) < HISTORY_PAGE:
                return

    async def sync_config(self, device_id: str, rest: DeviceRest) -> None:
        r = await rest.get("config")
        if not r.ok or not isinstance(r.body.get("config"), dict):
            return
        rev = r.body.get("revision")
        inv = {"inventory": r.body.get("inventory"), "hard_limits": r.body.get("hard_limits"),
               "secrets": r.body.get("secrets"), "sensor_types": r.body.get("sensor_types")}
        self.db.x("""UPDATE devices SET reported_revision=?, reported_config=?, reported_config_at=?,
                     reported_inventory=? WHERE device_id=?""",
                  (rev, json.dumps(r.body["config"]), now(), json.dumps(inv), device_id))

    async def sync_alarms(self, device_id: str, rest: DeviceRest) -> None:
        st = await rest.get("status")  # alarms are part of the status document
        if not st.ok:
            return
        self.apply_status(device_id, st.body, from_rest=False)

    def apply_status(self, device_id: str, st: dict, from_rest: bool) -> None:
        """Device alarms (and, as REST fallback, the state) from GET status."""
        rt = self.rt.get(device_id)
        if rt is None:
            return
        # Without MQTT the firmware version would only be read at adoption: refresh it from GET status, so an
        # update (USB or OTA) shows up on the server.
        dev = st.get("device") if isinstance(st.get("device"), dict) else {}
        fw = str(dev.get("fw_version", ""))[:32]
        row = self.device_row(device_id)
        if fw and row is not None and row["fw_version"] != fw:
            self.db.x("UPDATE devices SET fw_version=? WHERE device_id=?", (fw, device_id))
            self.db.audit("device_fw_version", None, device_id, f"{row['fw_version']} -> {fw}")
            self.publish_device(device_id)
        # Same for the hardware status badge (ADR-037): a REST-only device never sends MQTT meta.
        hw = {k: str(dev[k])[:32] for k in ("hw_status", "hil_report") if isinstance(dev.get(k), str)}
        if "hw_status" in hw and "hil_report" not in hw:
            hw["hil_report"] = ""
        if hw and any(rt.meta.get(k) != v for k, v in hw.items()):
            rt.meta = {**rt.meta, **hw}
            self.publish_device(device_id)
        self._see_boot(device_id, rt, str(st.get("boot_id", ""))[:16])  # before the alarms of this document
        self._fw_trial(device_id, rt.boot_id, fw)
        rt.sensors = sensors.parse(st)
        rt.sensors_at = time.monotonic()
        if row is not None and row["adopted"]:
            sensors.store(self.db, device_id, rt.sensors, sensors.watering_zone(st), now())
        alarms = [a for a in st.get("alarms", []) if isinstance(a, dict)][:MAX_DEVICE_ALARMS]
        seen = set()
        for a in alarms:
            aid = _int(a.get("id")) or 0
            code = str(a.get("code", ""))[:48]
            seen.add((code, aid))
            prev = self.db.one("SELECT id, acked, cleared_at FROM alarms WHERE device_id=? AND source='device' AND code=? "
                               "AND device_alarm_id=?", (device_id, code, aid))
            active = 1 if (a.get("active") or not a.get("acked")) else 0
            # A closed alarm that is back (same number after a restart), or one raised again after it was acknowledged.
            again = prev is not None and (prev["cleared_at"] is not None or (prev["acked"] and not a.get("acked")))
            if prev is None or again:
                self.write_alarms("""INSERT INTO alarms(device_id,source,code,severity,detail,device_alarm_id,active,acked,
                             raised_at) VALUES(?,?,?,?,?,?,?,?,?)
                             ON CONFLICT(device_id, source, code, device_alarm_id) DO UPDATE SET
                             severity=excluded.severity, detail=excluded.detail, active=excluded.active,
                             acked=excluded.acked, raised_at=excluded.raised_at, cleared_at=NULL""",
                          (device_id, "device", code, str(a.get("severity", "warning"))[:16],
                           str(a.get("detail", ""))[:128], aid, active, 1 if a.get("acked") else 0,
                           _utc(a.get("raised_utc")) or now()))
                # The code of a sensor alarm does not say which sensor it is, its detail does.
                self.notify("critical" if a.get("severity") == "critical" else "warning", "device_alarm", device_id,
                            f"{code} {str(a.get('detail', ''))[:64]}" if code.startswith("sensor_") else code)
            else:
                values = (active, 1 if a.get("acked") else 0, str(a.get("detail", ""))[:128])
                self.write_alarms("UPDATE alarms SET active=?, acked=?, detail=? WHERE id=? AND (active,acked,detail)<>(?,?,?)",
                                  (*values, prev["id"], *values))
        for r in self.db.q("SELECT id, code, device_alarm_id FROM alarms WHERE device_id=? AND source='device' "
                           "AND cleared_at IS NULL", (device_id,)):
            if (r["code"], r["device_alarm_id"]) not in seen:
                self.write_alarms("UPDATE alarms SET active=0, cleared_at=? WHERE id=?", (now(), r["id"]))
        rt.alarms = [{"source": "device", "id": _int(a.get("id")), "code": a.get("code"),
                      "severity": a.get("severity"), "active": a.get("active"), "acked": a.get("acked"),
                      "detail": a.get("detail", "")} for a in alarms]
        if from_rest:
            cur = st.get("current") if isinstance(st.get("current"), dict) else None
            starts = {_int(n.get("program_id")): _utc(n.get("utc")) for n in st.get("next_runs", []) if isinstance(n, dict)}
            next_runs = [utc for utc in starts.values() if utc]
            # Per program as over MQTT: without this a REST-only controller shows no programs and no planned starts.
            rt.programs = {pid: {"running": bool(cur and cur.get("program_id") == pid),
                                 "next_run": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(utc)) if utc else None}
                           for pid, utc in starts.items() if pid}
            rt.state = {
                "mode": st.get("mode"), "phase": st.get("phase"), "armed": st.get("armed"),
                "zone_id": cur.get("zone_id", 0) if cur else 0, "program_id": cur.get("program_id", 0) if cur else 0,
                "remaining_s": cur.get("remaining_s", 0) if cur else 0,
                "alarm": any(a.get("active") or not a.get("acked") for a in alarms), "alarms": len(alarms),
                "rain": bool((st.get("rain") or {}).get("active")), "time_valid": bool((st.get("time") or {}).get("valid")),
                "next_run": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(min(next_runs))) if next_runs else None,
                "uptime_s": st.get("uptime_s"), "revision": st.get("revision"),
                "simulated": bool((st.get("device") or {}).get("simulated")),
            }
            rt.state_source = "rest"
            rt.state_at = time.monotonic()
            for o in st.get("outputs", []):
                if isinstance(o, dict) and o.get("role") == "zone" and _int(o.get("zone_id")):
                    zid = int(o["zone_id"])
                    z = rt.zones.setdefault(zid, {})
                    z["output_state"] = o.get("state")
                    z["active"] = bool(cur and cur.get("zone_id") == zid and st.get("phase") == "watering")
                    z["remaining_s"] = cur.get("remaining_s", 0) if z["active"] else 0

    # ---- configuration drafts ------------------------------------------------------------------------------
    def _applying(self, device_id: str) -> bool:
        lock = self._draft_locks.get(device_id)
        return lock is not None and lock.locked()

    def save_draft(self, device_id: str, config: dict, base_revision: int, user: dict | None,
                   base_config: dict | None = None) -> dict:
        """An edit based on an older revision is refused, unless the client sends the configuration it started from: then it
        is kept as a draft in conflict, and the user decides with all three versions in view (audit S-29)."""
        row = self.device_row(device_id)
        if not row or row["reported_config"] is None:
            return {"error": "no_reported_config"}
        if self._applying(device_id):
            return {"error": "apply_in_progress"}
        stale = base_revision != row["reported_revision"]
        if stale and base_config is None:
            return {"error": "stale_base", "reported_revision": row["reported_revision"]}
        status = "conflict" if stale else "draft"
        self.db.x("""INSERT INTO config_drafts(device_id,base_revision,base_config,config,status,detail,attempts,
                     updated_at,updated_by) VALUES(?,?,?,?,?,'',0,?,?)
                     ON CONFLICT(device_id) DO UPDATE SET base_revision=excluded.base_revision,
                     base_config=excluded.base_config, config=excluded.config, status=excluded.status, detail='',
                     attempts=0, updated_at=excluded.updated_at, updated_by=excluded.updated_by""",
                  (device_id, base_revision, json.dumps(base_config) if stale else row["reported_config"], json.dumps(config),
                   status, now(), user["id"] if user else None))
        self.db.audit("config_draft_saved", user, device_id, f"base_revision={base_revision}")
        return {"ok": True, "status": status}

    async def apply_draft(self, device_id: str, user: dict | None, automatic: bool = False) -> dict:
        # One at a time, and the draft cannot change meanwhile: a second PUT would end in a false conflict, and a newer
        # draft would be deleted together with the one that was applied (audit S-14).
        if self._applying(device_id):
            return {"error": "apply_in_progress"}
        async with self._draft_locks.setdefault(device_id, asyncio.Lock()):
            return await self._apply_draft(device_id, user, automatic)

    async def _apply_draft(self, device_id: str, user: dict | None, automatic: bool) -> dict:
        d = self.db.one("SELECT * FROM config_drafts WHERE device_id=?", (device_id,))
        if d is None:
            return {"error": "no_draft"}
        rest = self.rest_client(device_id)
        if rest is None:
            return {"error": "rest_not_configured"}
        try:
            r = await rest.call("PUT", "config", {"expected_revision": d["base_revision"], "config": json.loads(d["config"])})
        except DeviceUnreachable as e:
            return {"error": "device_unreachable", "detail": str(e)}
        except DeviceNoAnswer as e:
            # Unknown whether it was applied: the next sync compares revisions.
            self.request_sync(device_id, "apply_unknown")
            return {"error": "no_answer", "detail": str(e)}
        status, detail = "draft", ""
        result: dict[str, Any]
        if r.ok:
            self.db.x("DELETE FROM config_drafts WHERE device_id=?", (device_id,))
            self.db.audit("config_applied", user, device_id, f"revision={r.body.get('revision')}")
            self.clear_server_alarm(device_id, "config_conflict")
            await self.sync_config(device_id, rest)
            result = {"ok": True, "revision": r.body.get("revision"), "persisted": r.body.get("persisted")}
        elif r.error == "revision_conflict":
            status, detail = "conflict", ""
            await self.sync_config(device_id, rest)
            self.raise_server_alarm(device_id, "config_conflict", "warning", "")
            result = {"error": "revision_conflict"}
        elif r.error == "busy":
            status, detail = "pending", "busy"
            result = {"error": "busy", "pending": True}
        elif r.error == "invalid_config":
            status, detail = "rejected", json.dumps(r.body.get("fields", []))[:2000]
            result = {"error": "invalid_config", "fields": r.body.get("fields", [])}
        else:
            status, detail = ("pending" if r.status in (429, 503) else "rejected"), r.error or str(r.status)
            result = {"error": r.error or "http_" + str(r.status)}
        if not r.ok:
            self.db.x("UPDATE config_drafts SET status=?, detail=?, attempts=attempts+?, last_attempt=? WHERE device_id=?",
                      (status, detail, 1 if automatic else 0, now(), device_id))
            if not automatic:
                self.db.audit("config_apply_failed", user, device_id, result.get("error", ""))
        self.publish_device(device_id)
        return result

    async def retry_draft(self, device_id: str) -> None:
        """A draft refused with 409 busy is retried when the controller reports idle (never a conflict)."""
        d = self.db.one("SELECT status, attempts, last_attempt FROM config_drafts WHERE device_id=?", (device_id,))
        rt = self.rt.get(device_id)
        if not d or d["status"] != "pending" or rt is None:
            return
        if d["attempts"] >= DRAFT_MAX_ATTEMPTS or (d["last_attempt"] and now() - d["last_attempt"] < DRAFT_RETRY_S):
            return
        if rt.state.get("phase") != "idle" or rt.state.get("zone_id"):
            return
        await self.apply_draft(device_id, None, automatic=True)

    def rebase_draft(self, device_id: str, user: dict | None) -> dict:
        row = self.device_row(device_id)
        d = self.db.one("SELECT * FROM config_drafts WHERE device_id=?", (device_id,))
        if not row or not d:
            return {"error": "no_draft"}
        if self._applying(device_id):
            return {"error": "apply_in_progress"}
        # The user's version stays, except for the sections the server may not change: with their old values every apply
        # would be refused (session_required) until the draft is thrown away (audit S-8).
        cfg, reported = json.loads(d["config"]), json.loads(row["reported_config"])
        for k in LOCAL_SECTIONS:
            cfg.pop(k, None)
            if k in reported:
                cfg[k] = reported[k]
        self.db.x("""UPDATE config_drafts SET base_revision=?, base_config=?, config=?, status='draft', detail='', attempts=0,
                     updated_at=? WHERE device_id=?""",
                  (row["reported_revision"], row["reported_config"], json.dumps(cfg), now(), device_id))
        self.db.audit("config_draft_rebased", user, device_id, f"base_revision={row['reported_revision']}")
        self.clear_server_alarm(device_id, "config_conflict")
        return {"ok": True}

    def discard_draft(self, device_id: str, user: dict | None) -> dict:
        if self._applying(device_id):
            return {"error": "apply_in_progress"}
        self.db.x("DELETE FROM config_drafts WHERE device_id=?", (device_id,))
        self.clear_server_alarm(device_id, "config_conflict")
        self.db.audit("config_draft_discarded", user, device_id)
        return {"ok": True}

    # ---- commands --------------------------------------------------------------------------------------------
    async def command(self, device_id: str, spec: P.CommandSpec, user: dict | None) -> dict:
        row = self.device_row(device_id)
        if not row or not row["adopted"]:
            return {"status": "failed", "result": "not_adopted"}
        err = spec.validate()
        if err:
            return {"status": "failed", "result": err}
        rt = self.rt.setdefault(device_id, Runtime(device_id))
        rid = P.new_request_id()
        args = {"object_id": spec.object_id, "duration_s": spec.duration_s, "mode": spec.mode}
        self.db.x("""INSERT INTO commands(request_id,device_id,command,args,status,user_id,created_at)
                     VALUES(?,?,?,?, 'created', ?, ?)""",
                  (rid, device_id, spec.name, json.dumps(args), user["id"] if user else None, now()))
        link = self.link(device_id)
        mqtt_up = link["mqtt"] == "up" and self.mqtt is not None and self.mqtt.connected
        rest = self.rest_client(device_id)
        topic_suffix = spec.mqtt_topic_suffix()
        results: list[tuple[str, str, str]] = []  # (channel, status, result)
        if spec.name == "stop":
            # Safe direction: every configured channel, concurrently (STOP is never deduplicated). The age of the last
            # state does not matter: an old state is no reason to leave a valve open.
            jobs = {}
            if self.mqtt is not None and self.mqtt.connected and rt.base_topic:
                jobs["mqtt"] = self._via_mqtt(device_id, rt, spec, rid)
            if rest is not None:
                jobs["rest"] = self._via_rest(rest, spec, rid)
            results = await self._first_ok(jobs)
        else:
            if link["status"] == "offline":
                results = [("", "failed", "device_offline")]
            else:
                use_rest_first = spec.name in ("arm", "ack") or topic_suffix is None
                if use_rest_first and rest is not None:
                    results = [await self._via_rest(rest, spec, rid)]
                elif mqtt_up and topic_suffix is not None:
                    results = [await self._via_mqtt(device_id, rt, spec, rid)]
                elif rest is not None and link["rest"] != "down":
                    results = [await self._via_rest(rest, spec, rid)]
                elif rest is not None:
                    results = [("rest", "failed", "device_offline")]
        if not results:
            results = [("", "failed", "no_channel")]
        order = ["ok", "duplicate", "rejected", "device_timeout", "unconfirmed", "failed"]
        best = min(results, key=lambda x: order.index(x[1]) if x[1] in order else 99)
        channel = "+".join(jobs) if spec.name == "stop" else "+".join(c for c, _, _ in results if c)
        status, result = best[1], best[2]
        self.db.x("UPDATE commands SET channel=?, status=?, result=?, done_at=? WHERE request_id=?",
                  (channel, status, result, now(), rid))
        self.db.audit("command", user, device_id, f"{spec.name} {spec.object_id or ''} -> {status}:{result}")
        if status in ("ok", "duplicate"):
            self._update_expected(rt, spec)
        elif status == "unconfirmed":
            self.notify("warning", "command_unconfirmed", device_id, spec.name)
        out = {"request_id": rid, "device_id": device_id, "command": spec.name, "object_id": spec.object_id,
               "channel": channel, "status": status, "result": result}
        self.hub.publish("command", out)
        self.publish_device(device_id)
        return out

    async def _first_ok(self, jobs: dict[str, Coroutine[Any, Any, tuple[str, str, str]]]) -> list[tuple[str, str, str]]:
        """Runs the jobs concurrently and returns with the first confirmation; without one, with every result."""
        async def guarded(channel: str, job: Coroutine[Any, Any, tuple[str, str, str]]) -> tuple[str, str, str]:
            try:
                return await job
            except Exception:  # an error on one channel must not hide the answer of the other
                log.exception("STOP over %s failed", channel)
                return channel, "failed", "internal"

        pending = {t for t in (self.spawn(guarded(c, j), f"stop-{c}") for c, j in jobs.items()) if t is not None}
        results: list[tuple[str, str, str]] = []
        while pending and not any(st == "ok" for _, st, _ in results):
            done, pending = await asyncio.wait(pending, return_when=asyncio.FIRST_COMPLETED)
            results += [t.result() for t in done]
        return results

    def _update_expected(self, rt: Runtime, spec: P.CommandSpec) -> None:
        if spec.name == "zone_start":
            dur = spec.duration_s or int(rt.zones.get(spec.object_id, {}).get("manual_duration_s", 0) or 0)
            if dur:
                rt.expected = {"zone_id": spec.object_id, "since": time.time(), "until": time.time() + dur}
        elif spec.name in ("stop", "disarm", "zone_stop", "program_stop"):
            rt.expected = None

    async def _via_mqtt(self, device_id: str, rt: Runtime, spec: P.CommandSpec, rid: str) -> tuple[str, str, str]:
        if self.mqtt is None:
            raise RuntimeError("MQTT link not configured")
        proto = int(self.device_row(device_id)["proto"] or 0)
        topic = f"{rt.base_topic}/{device_id}/cmd/{spec.mqtt_topic_suffix()}"
        fut: asyncio.Future[str] = asyncio.get_running_loop().create_future()
        self._pending[rid] = (device_id, fut)
        # Always also in the request-id-less fallback: a controller downgraded to 0.2.0 still has a retained proto 1
        # meta, but answers STOP without request_id (audit A-6).
        if spec.name == "stop":
            self._pending_stop.setdefault(device_id, []).append(fut)
        try:
            try:
                await self.mqtt.publish_command(topic, spec.mqtt_payload(rid, proto))
            except NotSent as e:
                return "mqtt", "failed", "transport:" + type(e).__name__
            except Exception as e:  # noqa: BLE001 - transport errors are reported, never raised to the user
                # The broker did not confirm the message, but the controller may have received it: "failed" would invite
                # the user to start again.
                log.warning("publish to %s not confirmed: %s", device_id, e)
                if not fut.done():
                    return "mqtt", "unconfirmed", "no_result"
            res = await asyncio.wait_for(fut, timeout=self.s.command_timeout_s)
        except asyncio.TimeoutError:
            return "mqtt", "unconfirmed", "no_result"
        finally:
            self._pending.pop(rid, None)
            lst = self._pending_stop.get(device_id)
            if lst and fut in lst:
                lst.remove(fut)
        return ("mqtt",) + _classify(res)

    async def _via_rest(self, rest: DeviceRest, spec: P.CommandSpec, rid: str) -> tuple[str, str, str]:
        method, path, body = spec.rest_call(rid)
        try:
            r = await rest.call(method, path, body)
        except DeviceUnreachable:
            return "rest", "failed", "device_unreachable"
        except DeviceNoAnswer:
            return "rest", "unconfirmed", "no_answer"
        if r.ok:
            if path == "stop" and r.body.get("ok") is False:
                return "rest", "device_timeout", "timeout"
            return "rest", ("duplicate" if r.body.get("duplicate") else "ok"), "duplicate" if r.body.get("duplicate") else "ok"
        if r.status == 503:
            return "rest", "device_timeout", r.error or "timeout"
        return "rest", "rejected", r.error or f"http_{r.status}"

    # ---- server alarms & notifications ---------------------------------------------------------------------
    def write_alarms(self, sql: str, args: Iterable[Any]) -> bool:
        """Every change of the alarm table goes through here, so the open pages always hear about it (audit S-28)."""
        changed = self.db.x(sql, args).rowcount > 0
        if changed:
            self.hub.publish("alarms", {})
        return changed

    def raise_server_alarm(self, device_id: str, code: str, severity: str, detail: str) -> None:
        prev = self.db.one("SELECT id, active FROM alarms WHERE device_id=? AND source='server' AND code=?",
                           (device_id, code))
        if prev and prev["active"]:
            return
        if prev:
            self.write_alarms("UPDATE alarms SET active=1, acked=0, raised_at=?, cleared_at=NULL, detail=? WHERE id=?",
                      (now(), detail, prev["id"]))
        else:
            self.write_alarms("""INSERT INTO alarms(device_id,source,code,severity,detail,device_alarm_id,active,raised_at)
                         VALUES(?, 'server', ?, ?, ?, 0, 1, ?)""", (device_id, code, severity, detail, now()))
        self.notify(severity, code, device_id, detail)

    def clear_server_alarm(self, device_id: str, code: str) -> bool:
        """True when the alarm was active."""
        # Server alarms describe conditions; once the condition is gone they are done (history: notifications).
        return self.write_alarms("UPDATE alarms SET active=0, acked=1, cleared_at=? WHERE device_id=? AND source='server' AND code=? AND active=1",
                                 (now(), device_id, code))

    def notify(self, level: str, code: str, device_id: str, detail: str) -> None:
        cur = self.db.x("INSERT INTO notifications(created_at,level,device_id,code,detail) VALUES(?,?,?,?,?)",
                        (now(), level, device_id, code, detail[:200]))
        n = {"id": cur.lastrowid, "created_at": now(), "level": level, "device_id": device_id, "code": code,
             "detail": detail[:200], "read": False}
        self.hub.publish("notification", n)
        if self.notifier is not None:
            self.spawn(self.notifier.deliver(n), "notify")

    # ---- background loops ------------------------------------------------------------------------------------
    def _rest_step(self) -> None:
        """REST status polling: every rest_poll_s while MQTT is not up for the device or it has sensors (their readings
        come only over REST, ADR-055), otherwise every 60 s (keeps the REST channel status honest). Also periodic
        full sync."""
        if not self._last_prune or time.monotonic() - self._last_prune >= 86400:
            sensors.prune(self.db, now())
            self._last_prune = time.monotonic()
        for dev in self.adopted_ids():
            rt = self.rt.setdefault(dev, Runtime(dev))
            rest = self.rest_client(dev)
            # A controller receiving firmware answers nothing else: asking it would only look like an outage.
            if rest is None or rt.rest_inflight or self.fw_jobs.get(dev, {}).get("state") == "uploading":
                continue
            slow = self.mqtt_channel(rt) == "up" and not rt.sensors
            interval = 60.0 if slow else self.s.rest_poll_s
            if time.monotonic() - rt.rest_at >= interval:
                rt.rest_inflight = True
                self.spawn(self._poll_status(dev, rt, rest), f"poll-{dev}")
            # Sooner while the history may tell how an update ended or why a zone the server started does not water.
            waiting = self.fw_jobs.get(dev, {}).get("state") == "restarting" or self.divergence(rt) is not None
            period = min(EXPLAIN_SYNC_S, self.s.sync_period_s) if waiting else self.s.sync_period_s
            last = self._last_sync.get(dev)
            if last is None or time.monotonic() - last >= period:
                self._last_sync[dev] = time.monotonic()
                self.request_sync(dev, "periodic")

    async def _poll_status(self, dev: str, rt: Runtime, rest: DeviceRest) -> None:
        try:
            r = await rest.get("status")
            if r.ok:
                self._rest_result(rt, True, "")
                use_state = self.mqtt_channel(rt) != "up"
                self.apply_status(dev, r.body, from_rest=use_state)
                self._touch(dev)
                row = self.device_row(dev)
                if row and r.body.get("revision") != row["reported_revision"]:
                    self.request_sync(dev, "revision")
                await self.retry_draft(dev)
            else:
                self._rest_result(rt, False, f"http_{r.status}")
        except (DeviceUnreachable, DeviceNoAnswer) as e:
            self._rest_result(rt, False, str(e))
        except Exception:
            log.exception("status of %s not stored", dev)
        finally:
            rt.rest_inflight = False
        self.publish_device(dev)

    def _watch_step(self) -> None:
        """Link status transitions -> server alarm device_offline + notifications."""
        for dev in self.adopted_ids():
            rt = self.rt.setdefault(dev, Runtime(dev))
            st = self.link(dev)["status"]
            if st != rt.last_status:
                if st == "offline":
                    self.raise_server_alarm(dev, "device_offline", "warning", "")
                # Also the alarm of an outage that began before this server started (last_status is "unknown" then).
                elif st in ("online", "degraded") and self.clear_server_alarm(dev, "device_offline"):
                    self.notify("info", "device_online", dev, "")
                rt.last_status = st  # last: after an error the next pass repeats the transition
                self.publish_device(dev)
            if rt.expected and time.time() > rt.expected["until"]:
                rt.expected = None
            job = self.fw_jobs.get(dev)
            if job and job["state"] == "restarting" and time.time() - job["started"] > firmware.CONFIRM_TIMEOUT_S:
                self._end_fw_job(dev, job, firmware.NOT_CONFIRMED)


def _int(v: Any) -> int | None:
    return v if isinstance(v, int) and not isinstance(v, bool) else None


def _utc(v: Any) -> int | None:
    """A controller timestamp, or None when it is outside a plausible window (bad RTC, corrupt record): one
    absurd value must not break statistics for everyone (audit B-9)."""
    t = _int(v)
    return t if t is not None and UTC_MIN <= t <= UTC_MAX else None


def _classify(res: str) -> tuple[str, str]:
    if res == "ok":
        return "ok", "ok"
    if res == "duplicate":
        return "duplicate", "duplicate"
    if res == "timeout":
        return "device_timeout", "timeout"
    return "rejected", res or "unknown"


_STATE_KEYS = ("mode", "phase", "armed", "zone_id", "zone_name", "program_id", "remaining_s", "alarm", "alarms",
               "rain", "next_run", "uptime_s", "time_valid", "simulated", "revision")


def _clean_state(o: dict) -> dict:
    out = {}
    for k in _STATE_KEYS:
        if k in o and isinstance(o[k], (str, int, float, bool, type(None))):
            v = o[k]
            out[k] = v[:64] if isinstance(v, str) else v
    return out


def _event_out(e: dict) -> dict:
    return {k: e.get(k) for k in ("seq", "utc", "type", "origin", "zone_id", "program_id", "value", "code", "detail")}
