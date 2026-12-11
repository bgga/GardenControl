"""Regression tests for the server audit of 0.3.0-dev (docs/AUDIT_REPORT.md, findings B-1 ... B-12)."""
import asyncio
import json

import pytest
from conftest import ADMIN_PW, Client, adopt
from fastapi.testclient import TestClient
from starlette.websockets import WebSocketDisconnect

from gcserver import api as api_mod


def _login(app, username, password) -> Client:
    tc = TestClient(app, base_url="http://testserver")
    tc.__enter__()
    c = Client(tc)
    r = c.post("/api/auth/login", json={"username": username, "password": password})
    assert r.status_code == 200, r.text
    c.csrf = r.json()["csrf"]
    return c


def _user(c, app, name, role="viewer") -> tuple[int, Client]:
    pw = f"{name}-password-1"
    assert c.post("/api/users", json={"username": name, "password": pw, "role": role}).status_code == 200
    uid = [u for u in c.get("/api/users").json()["users"] if u["username"] == name][0]["id"]
    return uid, _login(app, name, pw)


# B-1: chunked bodies (no Content-Length) are bounded by the bytes actually received
def test_chunked_body_is_bounded(admin):
    _app, c = admin

    def big():
        for _ in range(64):
            yield b"x" * 32768  # 2 MiB in total, no Content-Length

    r = c.tc.post("/api/auth/login", content=big(), headers={"Content-Type": "application/json"})
    assert r.status_code == 413 and r.json()["error"] == "payload_too_large"

    def small():
        yield json.dumps({"username": "admin", "password": ADMIN_PW}).encode()

    r = c.tc.post("/api/auth/login", content=small(), headers={"Content-Type": "application/json"})
    assert r.status_code == 200  # chunked requests within the limit still work


# B-2: an open WebSocket is closed once its session is revoked
@pytest.mark.parametrize("revoke", ["logout", "disable", "delete", "password"])
def test_ws_closed_after_revocation(admin, monkeypatch, revoke):
    monkeypatch.setattr(api_mod, "WS_RECHECK_S", 0.1)
    app, c = admin
    uid, v = _user(c, app, "v2")
    with v.tc.websocket_connect("/api/ws", headers={"Origin": "http://testserver"}) as ws:
        assert ws.receive_json()["type"] == "hello"
        if revoke == "logout":
            assert v.post("/api/auth/logout").status_code == 200
        elif revoke == "disable":
            assert c.patch(f"/api/users/{uid}", json={"disabled": True}).status_code == 200
        elif revoke == "delete":
            assert c.delete(f"/api/users/{uid}").status_code == 200
        else:
            assert c.patch(f"/api/users/{uid}", json={"password": "another-password-1"}).status_code == 200
        with pytest.raises(WebSocketDisconnect):
            for _ in range(100):
                ws.receive_json()


def test_ws_stays_open_for_a_valid_session(admin, monkeypatch):
    monkeypatch.setattr(api_mod, "WS_RECHECK_S", 0.05)
    monkeypatch.setattr(api_mod, "WS_PING_S", 0.2)
    app, c = admin
    _uid, v = _user(c, app, "v4")
    with v.tc.websocket_connect("/api/ws", headers={"Origin": "http://testserver"}) as ws:
        assert ws.receive_json()["type"] == "hello"
        assert ws.receive_json()["type"] == "ping"  # several re-checks passed, still connected


# B-3: viewers do not see the webhook secret; "without secrets" backups do not contain it
def test_webhook_secret_hidden_from_viewers_and_backups(admin):
    app, c = admin
    url = "http://homeassistant.lan:8123/api/webhook/SECRET-WEBHOOK-ID-123"
    assert c.put("/api/settings", json={"notifications": {"webhook_url": url, "min_level": "warning"}}).status_code == 200
    assert c.get("/api/settings").json()["notifications"]["webhook_url"] == url  # admin sees it
    _uid, v = _user(c, app, "v1")
    got = v.get("/api/settings").json()["notifications"]["webhook_url"]
    assert "SECRET" not in got and got.startswith("http://homeassistant.lan/")
    name = c.post("/api/backups").json()["name"]
    assert name.endswith("-nosecrets.sqlite")
    raw = (app.state.ctx.settings.data_dir / "backups" / name).read_bytes()
    assert b"SECRET-WEBHOOK-ID-123" not in raw
    assert c.get("/api/settings").json()["notifications"]["webhook_url"] == url  # live setting untouched


# B-4: a spray of junk user names from rotating addresses does not reset an existing user's back-off
def test_throttle_survives_spray():
    from gcserver.security import LoginThrottle
    t = LoginThrottle()
    for _ in range(12):
        t.failed("ip:192.0.2.1", "user:admin")
    assert t.retry_after("user:admin") >= 100
    for i in range(LoginThrottle.MAX_KEYS + 10):
        t.failed(f"ip:10.{i // 65536}.{(i // 256) % 256}.{i % 256}")
    assert t.retry_after("user:admin") >= 100
    assert len(t._fail) <= LoginThrottle.MAX_KEYS + 2


def test_unknown_user_names_get_no_throttle_entry(admin):
    app, c = admin
    for i in range(3):
        assert c.post("/api/auth/login", json={"username": f"nobody{i}", "password": "x" * 12}).status_code == 401
    assert not [k for k in app.state.ctx.throttle._fail if k.startswith("user:")]


# B-6a: an adopted controller's base topic is pinned; a second namespace cannot redirect commands or state
def test_base_topic_pinned_after_adoption(tmp_path):
    from gcserver import protocol as P
    from gcserver.db import Database
    from gcserver.hub import Hub
    from gcserver.manager import Manager
    from gcserver.settings import Settings

    class FakeMqtt:
        connected = True

        def __init__(self):
            self.published = []

        async def publish_command(self, topic, payload):
            self.published.append(topic)

    async def run():
        s = Settings()
        s.base_topics = ["gardencontrol", "gardencontrol-sim"]
        s.command_timeout_s = 0.2
        m = Manager(s, Database(tmp_path / "x.sqlite"), Hub())
        m.mqtt = FakeMqtt()
        await m.on_mqtt("gardencontrol/gc-real01/availability", b"online", True)
        await m.on_mqtt("gardencontrol/gc-real01/state", b'{"mode":"manual","phase":"watering","zone_id":1}', True)
        assert (await m.adopt("gc-real01", "Real", "", "", None))["ok"]
        await m.on_mqtt("gardencontrol-sim/gc-real01/availability", b"online", True)
        await m.on_mqtt("gardencontrol-sim/gc-real01/state", b'{"mode":"disarmed","phase":"idle","zone_id":0}', True)
        await m.command("gc-real01", P.CommandSpec("stop"), None)
        return m.mqtt.published, m.summary("gc-real01")["state"]

    published, state = asyncio.run(run())
    assert published == ["gardencontrol/gc-real01/cmd/stop"]
    assert state["phase"] == "watering"


# B-6b: a cmd_result is accepted only from the controller the command was sent to
def test_cmd_result_bound_to_device(tmp_path):
    from gcserver import protocol as P
    from gcserver.db import Database
    from gcserver.hub import Hub
    from gcserver.manager import Manager
    from gcserver.settings import Settings

    async def run():
        s = Settings()
        s.command_timeout_s = 0.3
        m = Manager(s, Database(tmp_path / "y.sqlite"), Hub())

        class FakeMqtt:
            connected = True

            async def publish_command(self, topic, payload):
                rid = json.loads(payload)["request_id"]
                asyncio.get_running_loop().create_task(m.on_mqtt(
                    "gardencontrol/gc-other1/cmd_result",
                    json.dumps({"command": "zone", "result": "ok", "request_id": rid}).encode(), False))

        m.mqtt = FakeMqtt()
        for d in ("gc-real01", "gc-other1"):
            await m.on_mqtt(f"gardencontrol/{d}/availability", b"online", True)
            await m.on_mqtt(f"gardencontrol/{d}/state", b'{"mode":"manual","phase":"idle","zone_id":0}', True)
            await m.adopt(d, d, "", "", None)
        return await m.command("gc-real01", P.CommandSpec("zone_start", 1, 60), None)

    r = asyncio.run(run())
    assert r["status"] != "ok"  # not confirmed by the other controller's result


# B-8: viewers cannot clear the shared unread state
def test_viewer_cannot_mark_notifications_read(admin):
    app, c = admin
    app.state.ctx.manager.notify("critical", "device_alarm", "gc-x1", "pump")
    _uid, v = _user(c, app, "v3")
    assert v.post("/api/notifications/read", json={"all": True}).status_code == 403
    assert c.get("/api/notifications").json()["unread"] >= 1
    assert c.post("/api/notifications/read", json={"all": True}).status_code == 200
    assert c.get("/api/notifications").json()["unread"] == 0


# B-9: implausible controller timestamps are stored as unknown; stats and calendar ranges are validated
def test_controller_timestamps_clamped(admin, device):
    app, c = admin
    assert adopt(c).status_code == 200
    m = app.state.ctx.manager
    ep = app.state.ctx.db.one("SELECT history_epoch FROM devices WHERE device_id='gc-fake01'")["history_epoch"]
    m.store_events("gc-fake01", ep, [{"seq": 900, "type": "zone_started", "zone_id": 1, "value": 60, "utc": 10**12},
                                     {"seq": 901, "type": "zone_stopped", "zone_id": 1, "value": 60, "utc": 10**12,
                                      "code": "completed"}])
    rows = app.state.ctx.db.q("SELECT utc FROM events WHERE device_id='gc-fake01' AND seq IN (900, 901)")
    assert [r["utc"] for r in rows] == [None, None]
    assert c.get("/api/stats").status_code == 200
    assert c.get("/api/stats?t_from=1&t_to=9000000000000").status_code == 422
    assert c.get("/api/calendar?t_from=1&t_to=9000000000000").status_code == 422
    assert c.get("/api/calendar").status_code == 200


# B-10: GC_ALLOWED_HOSTS also applies to the WebSocket
def test_ws_checks_allowed_hosts(tmp_path):
    from gcserver.app import create_app
    from gcserver.settings import Settings
    s = Settings()
    s.data_dir = tmp_path / "d"
    s.allowed_hosts = ["garden.example.lan"]
    app = create_app(s, background=False)
    with TestClient(app, base_url="http://garden.example.lan") as tc:
        code = app.state.ctx.setup.code
        assert tc.post("/api/setup", json={"code": code, "username": "admin", "password": ADMIN_PW}).status_code == 200
        ck = "gc_session=" + tc.cookies.get("gc_session")
        with pytest.raises(WebSocketDisconnect):
            with tc.websocket_connect("/api/ws", headers={"Host": "rebind.evil.example", "Cookie": ck}) as ws:
                ws.receive_json()
        # (the test client's WebSocket sends Host: testserver unless told otherwise)
        with tc.websocket_connect("/api/ws", headers={"Host": "garden.example.lan", "Cookie": ck}) as ws:
            assert ws.receive_json()["type"] == "hello"


# B-12: a rejected user change leaves no partial change behind
def test_user_patch_validates_before_writing(admin):
    app, c = admin
    uid, _v = _user(c, app, "v5")
    r = c.patch(f"/api/users/{uid}", json={"role": "operator", "password": "short"})
    assert r.status_code == 422
    assert [u for u in c.get("/api/users").json()["users"] if u["id"] == uid][0]["role"] == "viewer"


# A-7: a hole inside one history page (reboot jump, flash queue drop) is recorded, not skipped
def test_history_gap_inside_page(admin, device):
    from conftest import wait_for
    app, c = admin
    t0 = 1_800_000_000
    device.add_event("boot", t0, origin="system", code="poweron")
    device.add_event("mode_changed", t0 + 1, code="manual")
    device.seq = 130  # reboot jump while the server was away: 3..130 never existed for the server
    device.add_event("boot", t0 + 50, origin="system", code="poweron")
    device.add_event("mode_changed", t0 + 51, code="manual")
    assert adopt(c).status_code == 200
    db = app.state.ctx.db
    assert wait_for(lambda: db.one("SELECT synced_seq FROM devices WHERE device_id='gc-fake01'")["synced_seq"] == 132)
    gaps = [(g["after_seq"], g["before_seq"]) for g in db.q("SELECT after_seq, before_seq FROM history_gaps")]
    assert gaps == [(2, 131)]
