import asyncio
import json
import re

from conftest import adopt, wait_for
from gcserver import protocol as P

BASE = "gardencontrol"


def test_request_ids_unique_sortable_and_valid():
    ids = [P.new_request_id() for _ in range(2000)]
    assert len(set(ids)) == len(ids)
    assert all(P.REQUEST_ID_RE.match(i) and len(i) == 27 for i in ids)
    assert ids[0][:9] <= ids[-1][:9]  # millisecond timestamp prefix is ordered


def test_parse_topic():
    t = P.parse_topic("gardencontrol/gc-a1b2c3/zone/3/state", [BASE])
    assert (t.device_id, t.kind, t.object_id) == ("gc-a1b2c3", "zone_state", 3)
    assert P.parse_topic("gardencontrol/gc-a1b2c3/meta", [BASE]).kind == "meta"
    assert P.parse_topic("gardencontrol/GC-BAD/meta", [BASE]) is None
    assert P.parse_topic("gardencontrol/gc-a1b2c3/cmd/stop", [BASE]) is None  # never consume commands
    assert P.parse_topic("homeassistant/button/gc-a1b2c3/x/config", [BASE]) is None
    assert P.parse_topic("gardencontrol/gc-a1b2c3/zone/0/state", [BASE]) is None


def test_command_payloads_fit_and_carry_ids():
    rid = P.new_request_id()
    for spec in (P.CommandSpec("zone_start", 999, 86400), P.CommandSpec("arm", mode="service"),
                 P.CommandSpec("program_start", 12), P.CommandSpec("stop"), P.CommandSpec("disarm")):
        assert spec.validate() is None
        raw = spec.mqtt_payload(rid, proto=1, ts=1_800_000_000)
        assert len(raw) <= P.CMD_PAYLOAD_MAX
        body = json.loads(raw)
        assert body["request_id"] == rid
        if spec.start_like:
            assert body["ts"] == 1_800_000_000
    # Protocol 0 controllers only understand the plain-text disarm.
    assert P.CommandSpec("disarm").mqtt_payload(rid, proto=0) == b"disarmed"
    assert P.CommandSpec("relay_on", 1).validate() == "unknown_command"
    assert P.CommandSpec("zone_start", 0).validate() == "bad_object_id"


class FakeMqtt:
    """Stands in for MqttLink: records publications and lets the test answer with cmd_result."""

    def __init__(self, mgr, answer="ok", delay=0.05):
        self.mgr, self.answer, self.delay = mgr, answer, delay
        self.connected = True
        self.published = []

    async def publish_command(self, topic, payload):
        self.published.append((topic, payload))
        if self.answer is None:
            return
        body = json.loads(payload) if payload.startswith(b"{") else {}
        dev = topic.split("/")[1]
        cmd = topic.split("/cmd/", 1)[1]

        async def reply():
            await asyncio.sleep(self.delay)
            res = {"command": cmd, "result": self.answer, "proto": 1}
            if "request_id" in body:
                res["request_id"] = body["request_id"]
            await self.mgr.on_mqtt(f"{BASE}/{dev}/cmd_result", json.dumps(res).encode(), False)

        asyncio.get_running_loop().create_task(reply())


def _feed(c, mgr, dev, kind, obj, retain=True):
    payload = obj if isinstance(obj, bytes) else json.dumps(obj).encode()
    c.tc.portal.call(mgr.on_mqtt, f"{BASE}/{dev}/{kind}", payload, retain)


def test_mqtt_discovery_meta_state_and_commands(admin, device):
    app, c = admin
    mgr = app.state.ctx.manager
    fake = FakeMqtt(mgr)
    mgr.mqtt = fake
    meta = {"proto": 1, "device_id": "gc-fake01", "fw_version": "0.3.0-dev", "boot_id": "00000000000000aa",
            "config_revision": 0, "history_last_seq": 0, "caps": ["event_stream"], "api": "v1", "simulated": True}
    _feed(c, mgr, "gc-fake01", "meta", meta)
    _feed(c, mgr, "gc-fake01", "availability", b"online")
    _feed(c, mgr, "gc-fake01", "state", {"mode": "manual", "phase": "idle", "armed": True, "zone_id": 0,
                                         "remaining_s": 0, "alarm": False, "alarms": 0, "uptime_s": 5,
                                         "time_valid": True, "simulated": True, "revision": 0})
    d = c.get("/api/devices/gc-fake01").json()
    assert not d["adopted"] and d["proto"] == 1 and d["link"]["mqtt"] == "up"
    # Discovered (not adopted) controllers are never commanded and their events are not archived.
    assert c.post("/api/devices/gc-fake01/commands", json={"command": "stop"}).json()["result"] == "not_adopted"
    _feed(c, mgr, "gc-fake01", "event", {"seq": 1, "utc": 1, "type": "boot", "origin": "system"}, retain=False)
    assert app.state.ctx.db.one("SELECT COUNT(*) AS n FROM events")["n"] == 0
    assert adopt(c).status_code == 200
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 2, "duration_s": 30}).json()
    assert r["status"] == "ok" and r["channel"] == "mqtt"
    topic, payload = fake.published[-1]
    assert topic == "gardencontrol/gc-fake01/cmd/zone/2/start"
    body = json.loads(payload)
    assert body["request_id"] == r["request_id"] and body["duration_s"] == 30 and abs(body["ts"] - __import__("time").time()) < 5
    # Arming prefers REST (MQTT arming is disabled on controllers by default).
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "arm", "mode": "auto"}).json()
    assert r["channel"] == "rest" and r["status"] == "ok"
    # Rejection codes from the controller are reported verbatim.
    fake.answer = "already_active"
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 2}).json()
    assert (r["status"], r["result"]) == ("rejected", "already_active")
    # No result at all: unconfirmed, and the start is NOT retried or sent over REST.
    fake.answer = None
    n_rest = len([1 for m, p, b in device.requests if p.startswith("zones/")])
    n_pub = len(fake.published)
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 2}).json()
    assert r["status"] == "unconfirmed"
    assert len(fake.published) == n_pub + 1
    assert len([1 for m, p, b in device.requests if p.startswith("zones/")]) == n_rest
    # STOP goes over every available channel.
    fake.answer = "ok"
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "stop"}).json()
    assert r["status"] == "ok" and set(r["channel"].split("+")) == {"mqtt", "rest"}
    # Nothing the server publishes is retained (MqttLink.publish_command has retain=False; no other publisher).
    assert all("/cmd/" in t for t, _ in fake.published)


def test_event_stream_ingest_gap_and_reboot(admin, device):
    app, c = admin
    mgr = app.state.ctx.manager
    db = app.state.ctx.db
    mgr.mqtt = FakeMqtt(mgr)
    assert adopt(c).status_code == 200
    _feed(c, mgr, "gc-fake01", "meta", {"proto": 1, "device_id": "gc-fake01", "fw_version": "x",
                                        "boot_id": "00000000000000aa", "config_revision": 0,
                                        "history_last_seq": 0, "caps": [], "api": "v1"})
    for seq in (1, 2):
        _feed(c, mgr, "gc-fake01", "event", {"seq": seq, "utc": 1_800_000_000 + seq, "type": "mode_changed",
                                             "origin": "web", "boot_id": "00000000000000aa", "code": "manual"},
              retain=False)
    assert db.one("SELECT COUNT(*) AS n FROM events")["n"] == 2
    # Duplicate delivery (QoS1) is idempotent.
    _feed(c, mgr, "gc-fake01", "event", {"seq": 2, "utc": 1_800_000_002, "type": "mode_changed", "origin": "web"},
          retain=False)
    assert db.one("SELECT COUNT(*) AS n FROM events")["n"] == 2
    # A jump in the stream triggers a REST backfill of the missing events.
    device.seq = 4
    device.events = [{"seq": 3, "utc": 1_800_000_003, "type": "info", "origin": "system", "code": "x"},
                     {"seq": 4, "utc": 1_800_000_004, "type": "info", "origin": "system", "code": "y"}]
    _feed(c, mgr, "gc-fake01", "event", {"seq": 5, "utc": 1_800_000_005, "type": "info", "origin": "system"},
          retain=False)
    assert wait_for(lambda: db.one("SELECT COUNT(*) AS n FROM events")["n"] == 5)
    # New boot id: expected state dropped, restart notified.
    _feed(c, mgr, "gc-fake01", "meta", {"proto": 1, "device_id": "gc-fake01", "fw_version": "x",
                                        "boot_id": "00000000000000bb", "config_revision": 0,
                                        "history_last_seq": 5, "caps": [], "api": "v1"}, retain=False)
    notes = c.get("/api/notifications").json()["notifications"]
    assert any(n["code"] == "device_restarted" for n in notes)
    assert c.get("/api/devices/gc-fake01").json()["boot_id"] == "00000000000000bb"


def test_garbage_mqtt_input_is_ignored(admin):
    app, c = admin
    mgr = app.state.ctx.manager
    for topic, payload in ((f"{BASE}/gc-x/meta", b"{}"), (f"{BASE}/gc-abc123/state", b"\xff\xfe"),
                           (f"{BASE}/gc-abc123/state", b"[1,2]"), (f"{BASE}/gc-abc123/state", b"x" * 20000),
                           (f"{BASE}/gc-abc123/zone/abc/state", b"{}"), ("other/gc-abc123/state", b"{}")):
        c.tc.portal.call(mgr.on_mqtt, topic, payload, False)
    assert c.get("/api/devices").json()["devices"] == []
    # Bounded discovery: a flood of fake ids does not grow the table without limit.
    for i in range(80):
        c.tc.portal.call(mgr.on_mqtt, f"{BASE}/gc-flood{i:03d}/availability", b"online", True)
    assert len(c.get("/api/devices").json()["devices"]) == 64
    assert all(re.match(r"^gc-flood\d{3}$", d["device_id"]) for d in c.get("/api/devices").json()["devices"])
