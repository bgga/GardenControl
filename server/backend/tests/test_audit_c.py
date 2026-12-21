"""Regression tests for the audit of server 0.6.0-rc.2 (docs/AUDIT_0.6.0-rc.6.md), stage 1: alarms, STOP and link
supervision. Every test failed before its fix."""
import asyncio
import sqlite3
import time

import pytest
from conftest import ADMIN_PW, Client, adopt, wait_for
from fastapi.testclient import TestClient
from gcserver.app import create_app
from gcserver.mqtt_link import NotSent
from gcserver.settings import Settings
from test_protocol import FakeMqtt, _feed

DEV = "gc-fake01"
CRITICAL = {"id": 1, "code": "output_unknown", "severity": "critical", "active": True, "acked": False}


def _notes(db, code):
    return db.one("SELECT COUNT(*) AS n FROM notifications WHERE code=?", (code,))["n"]


def _alarm(db, code):
    return db.one("SELECT * FROM alarms WHERE code=?", (code,))


def _command(c, **body):
    return c.post(f"/api/devices/{DEV}/commands", json=body).json()


def _mqtt_controller(c, mgr, **state):
    """A controller connected over MQTT; adopted without REST unless the test adopts it itself."""
    _feed(c, mgr, DEV, "meta", {"proto": 1, "device_id": DEV, "boot_id": "00000000000000aa"})
    _feed(c, mgr, DEV, "availability", b"online")
    _feed(c, mgr, DEV, "state", {"mode": "manual", "phase": "idle", "armed": True, "zone_id": 0, "alarms": 0, **state})


def _adopt_mqtt_only(c):
    r = c.post(f"/api/devices/{DEV}/adopt", json={"name": "Fake", "rest_url": "", "api_token": ""})
    assert r.status_code == 200, r.text


# ---- S-1: alarm ids start at 1 again after every restart of the controller ----------------------------------

def test_same_alarm_after_a_controller_restart_is_a_new_alarm(admin, device):
    app, c = admin
    db = app.state.ctx.db
    assert adopt(c).status_code == 200
    device.alarms = [{**CRITICAL, "raised_utc": 1790000000}]
    assert wait_for(lambda: _alarm(db, "output_unknown"))
    device.alarms = []
    assert wait_for(lambda: _alarm(db, "output_unknown")["cleared_at"])
    device.boot_id = "00000000000000bb"
    device.alarms = [{**CRITICAL, "raised_utc": 1797000000}]
    assert wait_for(lambda: _notes(db, "device_alarm") == 2)
    a = _alarm(db, "output_unknown")
    assert a["active"] == 1 and a["acked"] == 0 and a["raised_at"] == 1797000000 and a["cleared_at"] is None


def test_alarm_that_is_back_right_after_the_restart_notifies_once(admin, device):
    app, c = admin
    db = app.state.ctx.db
    assert adopt(c).status_code == 200
    device.alarms = [{**CRITICAL, "raised_utc": 1790000000}]
    assert wait_for(lambda: _notes(db, "device_alarm") == 1)
    time.sleep(0.8)  # several polls of the same open alarm
    assert _notes(db, "device_alarm") == 1
    # The server never sees the list empty: the fault is there again at the first poll after the restart.
    device.boot_id = "00000000000000bb"
    device.alarms = [{**CRITICAL, "raised_utc": 1797000000}]
    assert wait_for(lambda: _notes(db, "device_alarm") == 2)
    # An old retained meta (MQTT switched off on the controller) must not look like another restart.
    _feed(c, app.state.ctx.manager, DEV, "meta", {"proto": 1, "device_id": DEV, "boot_id": "00000000000000aa"})
    time.sleep(0.8)
    assert _notes(db, "device_alarm") == 2 and _notes(db, "device_restarted") == 1


def test_late_answer_from_before_the_restart_is_no_second_restart(admin, device):
    app, c = admin
    m = app.state.ctx.manager
    assert adopt(c).status_code == 200
    assert wait_for(lambda: m.rt[DEV].boot_id == "00000000000000aa")
    _feed(c, m, DEV, "meta", {"proto": 1, "device_id": DEV, "boot_id": "00000000000000bb"}, retain=False)
    time.sleep(0.8)  # REST still reports the old boot id
    assert m.rt[DEV].boot_id == "00000000000000bb" and _notes(app.state.ctx.db, "device_restarted") == 1


def test_acknowledged_alarm_raised_again_notifies(admin, device):
    app, c = admin
    db = app.state.ctx.db
    assert adopt(c).status_code == 200
    device.alarms = [{**CRITICAL, "raised_utc": 1790000000}]
    assert wait_for(lambda: _notes(db, "device_alarm") == 1)
    device.alarms[0]["acked"] = True
    assert wait_for(lambda: _alarm(db, "output_unknown")["acked"] == 1)
    device.alarms = [{**CRITICAL, "raised_utc": 1790000500}]  # same entry, raised again on the controller
    assert wait_for(lambda: _notes(db, "device_alarm") == 2)
    assert _alarm(db, "output_unknown")["raised_at"] == 1790000500


def test_boot_id_seen_over_rest_survives_a_server_restart(admin, device):  # S-24
    app, c = admin
    assert adopt(c).status_code == 200
    device.boot_id = "00000000000000bb"
    assert wait_for(lambda: app.state.ctx.manager.device_row(DEV)["boot_id"] == "00000000000000bb")


# ---- S-2: STOP needs no fresh state ---------------------------------------------------------------------------

@pytest.mark.parametrize("availability", [b"online", b"offline"])
def test_stop_is_sent_although_the_last_state_is_old(admin, availability):
    app, c = admin
    mgr = app.state.ctx.manager
    mgr.mqtt = fake = FakeMqtt(mgr)
    _mqtt_controller(c, mgr, phase="watering", zone_id=1)
    _adopt_mqtt_only(c)
    _feed(c, mgr, DEV, "availability", availability)
    mgr.rt[DEV].mqtt_state_at = mgr.rt[DEV].state_at = time.monotonic() - 12
    assert mgr.link(DEV)["status"] == "offline"
    # A start is still refused at once: nobody knows what the controller is doing.
    assert _command(c, command="zone_start", object_id=1)["result"] == "device_offline"
    r = _command(c, command="stop")
    assert [t for t, _ in fake.published] == [f"gardencontrol/{DEV}/cmd/stop"]
    assert (r["status"], r["channel"]) == ("ok", "mqtt")


def test_stop_does_not_wait_for_the_silent_channel(admin):
    app, c = admin
    mgr = app.state.ctx.manager
    mgr.s.command_timeout_s = 3.0
    mgr.mqtt = FakeMqtt(mgr, answer=None)  # delivered, never confirmed
    _mqtt_controller(c, mgr)
    assert adopt(c).status_code == 200
    t0 = time.monotonic()
    r = _command(c, command="stop")
    assert r["status"] == "ok" and set(r["channel"].split("+")) == {"mqtt", "rest"}
    assert time.monotonic() - t0 < 2.0


# ---- S-11, S-30: outcome of a publication ---------------------------------------------------------------------

class PublishFails(FakeMqtt):
    def __init__(self, mgr, exc, answer="ok"):
        super().__init__(mgr, answer)
        self.exc = exc

    async def publish_command(self, topic, payload):
        await super().publish_command(topic, payload)
        await asyncio.sleep(0.2)  # the controller answers meanwhile
        raise self.exc


@pytest.mark.parametrize("exc,answer,expected", [
    (RuntimeError("Operation timed out"), "ok", ("ok", "ok")),                   # PUBACK lost, result received
    (RuntimeError("Operation timed out"), None, ("unconfirmed", "no_result")),   # nobody knows
    (NotSent("mqtt_not_connected"), None, ("failed", "transport:NotSent")),      # certainly not sent
])
def test_lost_puback_is_not_a_failure(admin, exc, answer, expected):
    app, c = admin
    mgr = app.state.ctx.manager
    mgr.mqtt = PublishFails(mgr, exc, answer)
    _mqtt_controller(c, mgr)
    _adopt_mqtt_only(c)
    r = _command(c, command="zone_start", object_id=1, duration_s=60)
    assert (r["status"], r["result"]) == expected
    assert len(mgr.mqtt.published) == 1  # never repeated
    _command(c, command="stop")
    assert not mgr._pending and not any(mgr._pending_stop.values())


# ---- S-4: background loops ------------------------------------------------------------------------------------

def test_background_loops_survive_a_database_error(admin, device):
    app, c = admin
    m = app.state.ctx.manager
    assert adopt(c).status_code == 200
    assert wait_for(lambda: m.link(DEV)["status"] == "online")
    orig = m.adopted_ids

    def broken():
        raise sqlite3.OperationalError("disk I/O error")

    m.adopted_ids = broken
    assert wait_for(lambda: c.get("/api/health").status_code == 503, 6)
    assert c.get("/api/health").json()["status"] == "background_failed"
    m.adopted_ids = orig
    assert wait_for(lambda: c.get("/api/health").status_code == 200, 10)
    n = len(device.requests)
    assert wait_for(lambda: len(device.requests) > n)
    assert not any(t.done() for t in m._loops)


# ---- S-5, S-16, S-18: offline alarm ---------------------------------------------------------------------------

def _server(tmp_path, device, **settings):
    s = Settings()
    s.data_dir = tmp_path / "data"
    s.rest_poll_s = 0.2
    s.sync_period_s = 3600
    s.rest_offline_s = 0.5
    for k, v in settings.items():
        setattr(s, k, v)
    return create_app(s, rest_transport=device.transport())


def _setup(app, tc):
    c = Client(tc)
    r = c.post("/api/setup", json={"code": app.state.ctx.setup.code, "username": "admin", "password": ADMIN_PW})
    c.csrf = r.json()["csrf"]
    return c


def test_offline_alarm_from_before_a_server_restart_is_cleared(tmp_path, device):
    app = _server(tmp_path, device)
    with TestClient(app, base_url="http://testserver") as tc:
        c = _setup(app, tc)
        assert adopt(c).status_code == 200
        db = app.state.ctx.db
        assert wait_for(lambda: app.state.ctx.manager.rt[DEV].last_status == "online")
        device.reachable = False
        assert wait_for(lambda: _notes(db, "device_offline") == 1, 8)
    device.reachable = True  # power is back: the controller and the server start together
    app = _server(tmp_path, device)
    with TestClient(app, base_url="http://testserver"):
        db = app.state.ctx.db
        assert wait_for(lambda: _alarm(db, "device_offline")["active"] == 0, 6)
        device.reachable = False  # the next real outage is reported again
        assert wait_for(lambda: _notes(db, "device_offline") == 2, 8)


def test_one_lost_rest_answer_is_not_an_outage(tmp_path, device):
    app = _server(tmp_path, device, rest_offline_s=15.0)
    with TestClient(app, base_url="http://testserver") as tc:
        c = _setup(app, tc)
        assert adopt(c).status_code == 200
        m = app.state.ctx.manager
        assert wait_for(lambda: m.link(DEV)["status"] == "online")
        device.reachable = False
        assert wait_for(lambda: m.rt[DEV].rest_ok is False)
        time.sleep(2.5)  # longer than the watch loop period
        assert m.link(DEV)["status"] == "online" and _notes(app.state.ctx.db, "device_offline") == 0
        m.rt[DEV].rest_ok_at -= 15.0
        assert m.link(DEV)["status"] == "offline"


def test_a_controller_receiving_firmware_is_not_polled(admin, device):
    app, c = admin
    m = app.state.ctx.manager
    assert adopt(c).status_code == 200
    assert wait_for(lambda: m.rt[DEV].last_status == "online")
    m.fw_jobs[DEV] = {"state": "uploading"}
    time.sleep(1.2)
    n = len(device.requests)
    time.sleep(2.5)
    assert len(device.requests) == n
    assert m.link(DEV)["status"] == "online" and _notes(app.state.ctx.db, "device_offline") == 0
