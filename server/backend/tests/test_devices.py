import json

import httpx

from conftest import adopt, wait_for
from fake_device import TOKEN


def test_adopt_verifies_identity_and_token(admin, device):
    app, c = admin
    # The URL must satisfy the controller's Host policy (no public domains).
    r = c.post("/api/devices/gc-fake01/adopt", json={"rest_url": "http://example.com", "api_token": TOKEN})
    assert r.status_code == 422 and r.json()["error"] == "host_not_allowed_by_controller"
    # A token for one controller can never be attached to another id.
    r = adopt(c, device_id="gc-other1")
    assert r.status_code == 409 and r.json()["error"] == "device_id_mismatch"
    r = adopt(c, token="gct_" + "b" * 64)
    assert r.status_code == 409 and r.json()["error"] == "token_rejected"
    device.reachable = False
    assert adopt(c).json()["error"] == "device_unreachable"
    device.reachable = True
    # An HTTP error of the controller is reported with its status (was a TypeError -> HTTP 500: "status" clashed
    # with the ApiError parameter).
    orig = device.handle
    device.handle = lambda req: httpx.Response(503, json={"error": "busy"}) if req.url.path.endswith("/info") else orig(req)
    app.state.ctx.manager.rest_transport = device.transport()
    r = adopt(c)
    assert r.status_code == 409 and r.json() == {"error": "device_info_failed", "status": 503}, r.text
    device.handle = orig
    app.state.ctx.manager.rest_transport = device.transport()
    r = adopt(c)
    assert r.status_code == 200, r.text
    d = r.json()["device"]
    assert d["adopted"] and d["proto"] == 1 and d["simulated"]
    # Token is never returned by the API.
    assert TOKEN not in json.dumps(c.get("/api/devices").json())


def test_sync_history_config_runs_and_gaps(admin, device):
    app, c = admin
    t0 = 1_800_000_000
    device.add_event("boot", t0, origin="system", code="poweron")
    device.add_event("zone_started", t0 + 10, zone_id=1, value=300)
    device.add_event("zone_stopped", t0 + 310, zone_id=1, value=300, code="completed")
    assert adopt(c).status_code == 200
    db = app.state.ctx.db
    assert wait_for(lambda: db.one("SELECT synced_seq FROM devices WHERE device_id='gc-fake01'")["synced_seq"] == 3)
    assert wait_for(lambda: db.one("SELECT reported_revision FROM devices")["reported_revision"] == 0)
    runs = c.get("/api/runs?t_from=0&t_to=2000000000").json()["runs"]
    assert len(runs) == 1 and runs[0]["actual_s"] == 300 and runs[0]["planned_s"] == 300
    assert runs[0]["started_utc"] == t0 + 10
    # Ring overwritten while the server was away: the gap is recorded, not hidden.
    device.seq = 10
    device.add_event("zone_started", t0 + 1000, zone_id=2, value=60)
    device.add_event("zone_stopped", t0 + 1030, zone_id=2, value=30, code="stop_all")
    c.post("/api/devices/gc-fake01/sync")
    assert wait_for(lambda: db.one("SELECT synced_seq FROM devices")["synced_seq"] == 12)
    gaps = c.get("/api/history/gaps").json()["gaps"]
    assert gaps and gaps[0]["after_seq"] == 3 and gaps[0]["before_seq"] == 11
    # History restarted on the controller (flash erased): new epoch, nothing overwritten.
    device.events.clear()
    device.seq = 0
    device.add_event("boot", t0 + 5000, origin="system")
    c.post("/api/devices/gc-fake01/sync")
    assert wait_for(lambda: db.one("SELECT history_epoch FROM devices")["history_epoch"] == 1)
    assert wait_for(lambda: db.one("SELECT COUNT(*) AS n FROM events")["n"] == 6)


def test_config_draft_apply_conflict_rebase_and_busy(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    db = app.state.ctx.db
    assert wait_for(lambda: db.one("SELECT reported_revision FROM devices")["reported_revision"] == 0)
    cfg = c.get("/api/devices/gc-fake01/config").json()["reported"]["config"]
    cfg["zones"][0]["name"] = "Lawn"
    assert c.put("/api/devices/gc-fake01/config/draft", json={"base_revision": 5, "config": cfg}).json()["error"] == "stale_base"
    assert c.put("/api/devices/gc-fake01/config/draft", json={"base_revision": 0, "config": cfg}).status_code == 200
    r = c.post("/api/devices/gc-fake01/config/draft/apply")
    assert r.status_code == 200 and r.json()["revision"] == 1
    assert device.config["zones"][0]["name"] == "Lawn"
    assert c.get("/api/devices/gc-fake01/config").json()["draft"] is None
    # Local change on the controller meanwhile -> conflict, never overwritten automatically.
    cfg["zones"][1]["name"] = "Hedge"
    assert c.put("/api/devices/gc-fake01/config/draft", json={"base_revision": 1, "config": cfg}).status_code == 200
    device.revision = 2
    device.config = dict(device.config, adjust_pct=80)
    r = c.post("/api/devices/gc-fake01/config/draft/apply")
    assert r.status_code == 409 and r.json()["error"] == "revision_conflict"
    conf = c.get("/api/devices/gc-fake01/config").json()
    assert conf["draft"]["status"] == "conflict" and conf["reported"]["revision"] == 2
    assert any(a["code"] == "config_conflict" for a in c.get("/api/alarms").json()["alarms"])
    assert device.config["zones"][1]["name"] == "Back"
    assert c.post("/api/devices/gc-fake01/config/draft/rebase").status_code == 200
    # Busy (watering): kept pending, retried automatically once the controller is idle.
    device.busy = True
    r = c.post("/api/devices/gc-fake01/config/draft/apply")
    assert r.status_code == 409 and r.json()["pending"] is True
    assert c.get("/api/devices/gc-fake01/config").json()["draft"]["status"] == "pending"
    device.busy = False
    db.x("UPDATE config_drafts SET last_attempt=0")
    assert wait_for(lambda: device.revision == 3, timeout=8)
    assert device.config["zones"][1]["name"] == "Hedge"
    assert not any(a["code"] == "config_conflict" for a in c.get("/api/alarms").json()["alarms"])


def test_invalid_config_rejected_with_fields(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    assert wait_for(lambda: app.state.ctx.db.one("SELECT reported_revision FROM devices")["reported_revision"] == 0)
    cfg = dict(device.config, zones=[])
    assert c.put("/api/devices/gc-fake01/config/draft", json={"base_revision": 0, "config": cfg}).status_code == 200
    r = c.post("/api/devices/gc-fake01/config/draft/apply")
    assert r.status_code == 422 and r.json()["fields"][0]["code"] == "unknown_ref"
    assert device.revision == 0


def test_commands_over_rest(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 1, "duration_s": 60})
    assert r.json()["status"] == "rejected" and r.json()["result"] == "disarmed"
    assert c.post("/api/devices/gc-fake01/commands", json={"command": "arm", "mode": "manual"}).json()["status"] == "ok"
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 1, "duration_s": 60}).json()
    assert r["status"] == "ok" and r["channel"] == "rest" and r["request_id"].startswith("s")
    sent = [b for m, p, b in device.requests if p == "zones/1/start"]
    assert sent[-1]["request_id"] == r["request_id"] and sent[-1]["duration_s"] == 60
    assert c.get("/api/devices/gc-fake01").json()["expected"]["zone_id"] == 1
    # Unknown commands and raw relay control do not exist.
    assert c.post("/api/devices/gc-fake01/commands", json={"command": "relay_on", "object_id": 1}).json()["result"] == "unknown_command"
    assert c.post("/api/devices/gc-fake01/commands", json={"command": "arm", "mode": "bogus"}).json()["result"] == "invalid_mode"
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "stop"}).json()
    assert r["status"] == "ok"
    assert c.get("/api/devices/gc-fake01").json()["expected"] is None
    # Unreachable controller: a start is not sent anywhere else and not retried.
    device.reachable = False
    n = len(device.requests)
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 1}).json()
    assert r["status"] == "failed"
    assert len(device.requests) == n
    hist = c.get("/api/commands?device_id=gc-fake01").json()["commands"]
    assert hist[0]["command"] == "zone_start" and hist[0]["status"] == "failed"
    audit = c.get("/api/audit").json()["audit"]
    assert any(a["action"] == "command" for a in audit)


def test_offline_detection_and_alarm(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["link"]["status"] == "online")
    device.reachable = False
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["link"]["status"] == "offline", timeout=6)
    assert wait_for(lambda: any(a["code"] == "device_offline" for a in c.get("/api/alarms").json()["alarms"]), timeout=6)
    r = c.post("/api/devices/gc-fake01/commands", json={"command": "zone_start", "object_id": 1}).json()
    assert r["result"] == "device_offline"
    device.reachable = True
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["link"]["status"] == "online", timeout=6)
    assert wait_for(lambda: not any(a["code"] == "device_offline" and a["active"]
                                    for a in c.get("/api/alarms").json()["alarms"]), timeout=6)


def test_device_alarms_synced_and_ack_forwarded(admin, device):
    app, c = admin
    device.alarms = [{"id": 3, "code": "readback_failed", "severity": "critical", "active": False, "acked": False,
                      "detail": "local:1", "raised_utc": 1_800_000_000}]
    assert adopt(c).status_code == 200
    assert wait_for(lambda: any(a["code"] == "readback_failed" for a in c.get("/api/alarms").json()["alarms"]))
    a = [a for a in c.get("/api/alarms").json()["alarms"] if a["code"] == "readback_failed"][0]
    r = c.post(f"/api/alarms/{a['id']}/ack").json()
    assert r["status"] == "ok"
    assert ("POST", "alarms/3/ack", {}) in device.requests
    notes = c.get("/api/notifications").json()
    assert any(n["code"] == "device_alarm" and n["level"] == "critical" for n in notes["notifications"])


def test_alarm_gone_from_device_is_acknowledged_on_the_server(admin, device):
    """A controller restart empties its RAM alarm list: the server marks the alarm cleared, and acknowledging it must
    close the record without asking the controller (which would answer not_found)."""
    app, c = admin
    device.alarms = [{"id": 1, "code": "time_invalid", "severity": "warning", "active": True, "acked": False,
                      "detail": "", "raised_utc": 1_800_000_000}]
    assert adopt(c).status_code == 200
    assert wait_for(lambda: any(a["code"] == "time_invalid" for a in c.get("/api/alarms").json()["alarms"]))
    device.alarms = []  # restart

    def cleared():
        return [a for a in c.get("/api/alarms").json()["alarms"] if a["code"] == "time_invalid" and not a["active"]]

    assert wait_for(lambda: bool(cleared()), timeout=6)
    a = cleared()[0]
    assert a["acked"] == 0  # still listed: nobody acknowledged it
    before = len(device.requests)
    assert c.post(f"/api/alarms/{a['id']}/ack").json() == {"ok": True}
    assert not any(r[1].startswith("alarms/") for r in device.requests[before:])
    assert not any(x["code"] == "time_invalid" for x in c.get("/api/alarms").json()["alarms"])
    hist = c.get("/api/alarms?active=0").json()["alarms"]
    assert any(x["code"] == "time_invalid" and x["acked"] == 1 for x in hist)


def test_firmware_version_refreshed_over_rest(admin, device):
    """A controller updated by USB or OTA, linked only over REST, must show its new version on the server."""
    app, c = admin
    assert adopt(c).status_code == 200
    old = device.fw_version
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["fw_version"] == old)
    device.fw_version = "9.9.9-test"
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["fw_version"] == "9.9.9-test", timeout=6)


def test_rest_only_device_keeps_the_start_of_every_program(admin, device):
    """Without MQTT program topics the starts come from GET status; they used to collapse into one `next_run`."""
    app, c = admin
    assert adopt(c).status_code == 200
    device.next_runs = [{"program_id": 1, "utc": 1797571200}, {"program_id": 2, "utc": 1797500000}, {"program_id": 3, "utc": None}]
    want = [{"id": 1, "running": False, "next_run": "2026-12-18T05:20:00Z"},
            {"id": 2, "running": False, "next_run": "2026-12-17T09:33:20Z"}, {"id": 3, "running": False, "next_run": None}]
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["programs"] == want, timeout=6)
    assert c.get("/api/devices/gc-fake01").json()["state"]["next_run"] == "2026-12-17T09:33:20Z"


def test_hardware_status_refreshed_over_rest(admin, device):
    """ADR-037: the HIL_VALIDATED badge of a REST-only controller comes from GET status, not only MQTT meta."""
    app, c = admin
    assert adopt(c).status_code == 200
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["hw_status"] == "UNVERIFIED_HARDWARE", timeout=6)
    device.hw_status, device.hil_report = "HIL_VALIDATED", "0.4.0"
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["hil_report"] == "0.4.0", timeout=6)
    assert c.get("/api/devices/gc-fake01").json()["hw_status"] == "HIL_VALIDATED"


def test_forget_device(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    assert c.delete("/api/devices/gc-fake01").status_code == 200
    assert c.get("/api/devices").json()["devices"] == []
