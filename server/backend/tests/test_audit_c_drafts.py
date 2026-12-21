"""Regression tests for the audit of server 0.6.0-rc.2 (docs/AUDIT_0.6.0-rc.6.md), stages 3 and 4: configuration drafts,
backups, firmware updates and the state of a controller. Every test failed before its fix."""
import asyncio
import re
import sqlite3
import subprocess
import sys
import threading
import time
from pathlib import Path

import pytest
from conftest import adopt, wait_for
from fastapi.testclient import TestClient
from gcserver import backup, firmware
from gcserver.db import Database
from gcserver.manager import LOCAL_SECTIONS
from gcserver.rest_client import Reply
from gcserver.settings import Settings
from test_firmware_ota import controller_image

DEV = "gc-fake01"
CFG = f"/api/devices/{DEV}/config"
API_CPP = Path(__file__).resolve().parents[3] / "components/gc_core/src/api.cpp"


@pytest.fixture
def ready(admin, device):
    """An adopted controller whose configuration was read."""
    app, c = admin
    assert adopt(c).status_code == 200
    m = app.state.ctx.manager
    assert wait_for(lambda: m.device_row(DEV)["reported_config"] and m.link(DEV)["status"] == "online")
    return app, c, m


def _reported(c):
    r = c.get(CFG).json()["reported"]
    return r["revision"], r["config"]


def _sync_to(c, m, revision):
    c.post(f"/api/devices/{DEV}/sync")
    assert wait_for(lambda: m.device_row(DEV)["reported_revision"] == revision)


# ---- S-8: sections that only the controller's own panel may change ----------------------------------------------

def test_local_sections_match_the_firmware():
    src = re.search(r"kSessionOnlySections\[\] = \{(.*?)\};", API_CPP.read_text(encoding="utf-8"), re.S)
    assert set(re.findall(r'"(\w+)"', src[1])) == set(LOCAL_SECTIONS)


def test_rebased_draft_takes_over_local_sections(ready, device):
    _, c, m = ready
    rev, cfg = _reported(c)
    assert c.put(CFG + "/draft", json={"base_revision": rev, "config": {**cfg, "adjust_pct": 80}}).status_code == 200
    # Meanwhile the owner changes the host name in the panel and the firmware adds a section the draft does not know.
    device.config = {**device.config, "network": {"hostname": "ogrod2", "dhcp": True}, "rain": {"delay_s": 90}, "revision": rev + 1}
    device.config.pop("inputs")
    device.revision = rev + 1
    _sync_to(c, m, rev + 1)
    assert c.post(CFG + "/draft/apply").json()["error"] == "revision_conflict"
    assert c.post(CFG + "/draft/rebase").status_code == 200
    d = c.get(CFG).json()["draft"]["config"]
    assert d["adjust_pct"] == 80 and d["network"]["hostname"] == "ogrod2" and d["rain"] == {"delay_s": 90} and "inputs" not in d


# ---- S-12: weather suggestion ------------------------------------------------------------------------------------

def test_weather_suggestion_does_not_replace_an_outdated_draft(ready, device):
    _, c, m = ready
    rev, cfg = _reported(c)
    cfg["programs"][0]["name"] = "MY EDIT"
    c.put(CFG + "/draft", json={"base_revision": rev, "config": cfg})
    device.revision = rev + 1
    _sync_to(c, m, rev + 1)
    r = c.post("/api/weather/drafts", json={"device_ids": [DEV], "adjust_pct": 80}).json()
    assert r == {"results": {DEV: "draft_conflict"}}
    d = c.get(CFG).json()["draft"]
    assert d["config"]["programs"][0]["name"] == "MY EDIT" and d["config"]["adjust_pct"] == 100


# ---- S-14, S-29: a draft while it is being applied, and one based on an older revision ------------------------------

def test_a_draft_is_applied_once_and_stays_as_it_was_sent(ready, device):
    app, c, m = ready
    m.s.rest_poll_s = 60
    rev, cfg = _reported(c)
    c.put(CFG + "/draft", json={"base_revision": rev, "config": {**cfg, "device_name": "first"}})
    rest = m._rest[DEV]
    orig = rest.call

    async def slow(method, path, body=None, auth=True):
        if method == "PUT":
            await asyncio.sleep(0.4)
        return await orig(method, path, body, auth)

    rest.call = slow

    async def together():
        first = asyncio.create_task(m.apply_draft(DEV, None))
        await asyncio.sleep(0.1)
        second = await m.apply_draft(DEV, None)
        saved = m.save_draft(DEV, {**cfg, "device_name": "second"}, rev, None)
        rebased, discarded = m.rebase_draft(DEV, None), m.discard_draft(DEV, None)
        return await first, second, saved, rebased, discarded

    first, *others = c.tc.portal.call(together)
    assert first["ok"] and others == [{"error": "apply_in_progress"}] * 4
    assert device.config["device_name"] == "first"
    assert sum(1 for x in device.requests if x[:2] == ("PUT", "config")) == 1
    assert c.get("/api/alarms").json()["alarms"] == []


def test_an_edit_of_an_older_revision_is_kept_as_a_conflict(ready, device):
    _, c, m = ready
    rev, cfg = _reported(c)
    device.config = {**device.config, "adjust_pct": 55, "revision": rev + 1}
    device.revision = rev + 1
    _sync_to(c, m, rev + 1)
    edit = {"base_revision": rev, "config": {**cfg, "device_name": "Edited"}}
    assert c.put(CFG + "/draft", json=edit).json()["error"] == "stale_base"  # as before for a client without the base
    assert c.put(CFG + "/draft", json={**edit, "base_config": cfg}).json() == {"ok": True, "status": "conflict"}
    d = c.get(CFG).json()["draft"]
    assert (d["status"], d["base_revision"], d["base_config"]["adjust_pct"], d["config"]["device_name"]) == ("conflict", rev, 100, "Edited")
    # The draft in conflict can be edited again and is applied after the usual decision.
    again = {"base_revision": rev, "base_config": cfg, "config": {**cfg, "device_name": "Edited twice"}}
    assert c.put(CFG + "/draft", json=again).json()["status"] == "conflict"
    assert c.post(CFG + "/draft/rebase").status_code == 200 and c.post(CFG + "/draft/apply").json()["ok"]
    assert device.config["device_name"] == "Edited twice"


# ---- S-13, S-19: backups --------------------------------------------------------------------------------------------

def test_failed_backups_leave_no_file_and_never_replace_good_ones(tmp_path, monkeypatch):
    db = Database(tmp_path / "gcserver.sqlite")
    d = backup.backups_dir(tmp_path)
    for day in range(1, 8):
        db.backup_to(d / f"gcserver-2026120{day}-000000-auto.sqlite")
    (d / "gcserver-20261209-000000-auto.sqlite").write_bytes(b"")  # left by an older version on a full disk
    good = db.backup_to

    def disk_full(target):
        good(target)
        target.write_bytes(target.read_bytes()[:8192])
        raise sqlite3.OperationalError("database or disk is full")

    monkeypatch.setattr(db, "backup_to", disk_full)
    with pytest.raises(sqlite3.OperationalError):
        backup.create(db, tmp_path, True, "auto")
    backup.prune(tmp_path, 7)
    left = sorted(d.iterdir())
    assert len(left) == 7 and all(backup.validate(f) is None for f in left), left


def test_copy_before_a_restore_has_the_last_writes(tmp_path):
    data = tmp_path / "d"
    data.mkdir()
    code = ("import os,sys; from pathlib import Path; from gcserver.db import Database\n"
            f"db = Database(Path({str(data)!r}) / 'gcserver.sqlite')\n"
            "for i in range(200): db.audit('row', None, '', str(i))\n"
            "os._exit(9)")  # power loss: no checkpoint
    subprocess.run([sys.executable, "-c", code], cwd=Path(backup.__file__).parents[1])
    other = Database(tmp_path / "other.sqlite")
    other.conn.execute("PRAGMA wal_checkpoint(TRUNCATE)")
    other.close()
    assert backup.stage_restore(tmp_path / "other.sqlite", data) is None
    assert backup.apply_pending(data, data / "gcserver.sqlite")
    con = sqlite3.connect(next((data / "backups").glob("*pre-restore.sqlite")))
    assert con.execute("SELECT COUNT(*) FROM audit").fetchone()[0] == 200
    con.close()


# ---- S-25: transactions --------------------------------------------------------------------------------------------

def test_a_failed_transaction_leaves_the_database_usable(tmp_path):
    db = Database(tmp_path / "a.sqlite")
    db.conn.execute("PRAGMA busy_timeout=100")
    other = sqlite3.connect(tmp_path / "a.sqlite", isolation_level=None)
    other.execute("BEGIN IMMEDIATE")
    with pytest.raises(sqlite3.OperationalError):
        with db.tx():
            pass
    other.execute("ROLLBACK")
    t = threading.Thread(target=lambda: db.audit("from a worker thread"), daemon=True)
    t.start()
    t.join(3)
    assert not t.is_alive()
    # An error that already ended the transaction (sqlite does that on a full disk) must stay the one that is reported.
    with pytest.raises(ZeroDivisionError):
        with db.tx() as c:
            c.execute("ROLLBACK")
            raise ZeroDivisionError
    with db.tx() as c:
        c.execute("DELETE FROM audit")


# ---- S-30: odd input ------------------------------------------------------------------------------------------------

BIG = 10**30


@pytest.mark.parametrize("method,path,body", [
    ("POST", f"/api/alarms/{BIG}/ack", "{}"), ("GET", f"/api/runs?t_from={BIG}", None), ("GET", f"/api/events?offset={BIG}", None),
    ("POST", "/api/notifications/read", f'{{"ids":[{BIG}]}}'), ("GET", "/api/backups/%00", None),
    ("PATCH", f"/api/devices/{DEV}", '{"name":"\\ud800"}'), ("POST", f"/api/devices/{DEV}/commands", '{"command":"\\ud800"}'),
    ("POST", "/api/auth/login", '{"username":"\\ud800","password":"x"}'),
    ("PUT", f"/api/devices/{DEV}/zones/1/meta", '{"flow_lpm":NaN}'),
    ("PUT", CFG + "/draft", '{"base_revision":0,"config":{"adjust_pct":Infinity}}'),
    ("PUT", "/api/settings", '{"timezone":"Europe"}'), ("PUT", "/api/settings", '{"weather":{"reference_et0_mm":"nan"}}'),
    ("PUT", "/api/settings", '{"notifications":{"webhook_url":"http://[::1"}}'),
    ("PUT", "/api/settings", '{"notifications":{"webhook_url":"http://a:99999999/"}}'),
])
def test_odd_input_is_refused_not_a_server_error(ready, method, path, body):
    app, c, _ = ready
    tc = TestClient(app, base_url="http://testserver", raise_server_exceptions=False, cookies=c.tc.cookies)
    r = tc.request(method, path, content=body, headers={"X-CSRF-Token": c.csrf, "Content-Type": "application/json"})
    assert 400 <= r.status_code < 500, (r.status_code, r.text)
    assert r.json()["error"]
    assert tc.get("/api/settings").status_code == 200 and tc.get(CFG).status_code == 200


def test_odd_csrf_header_and_controller_answer(ready, device, monkeypatch):
    app, c, _ = ready
    tc = TestClient(app, base_url="http://testserver", raise_server_exceptions=False, cookies=c.tc.cookies)
    assert tc.post("/api/auth/logout", headers={"X-CSRF-Token": b"\xf3\xff"}).status_code == 403
    orig = device._j
    monkeypatch.setattr(device, "_j", lambda o, s=200: orig({**o, "proto": "x"} if "api" in o else o, s))
    assert adopt(c).status_code == 200


def test_weather_is_fetched_soon_after_the_host_starts(tmp_path, monkeypatch):
    from gcserver import app as app_module
    calls = []

    async def fetch(*_a):
        calls.append(1)

    async def soon(_s, real=asyncio.sleep):
        await real(0.01)

    monkeypatch.setattr(app_module.weather, "fetch", fetch)
    monkeypatch.setattr(app_module.weather, "config", lambda _db: {"enabled": True})
    real = time.monotonic
    t0 = real()
    monkeypatch.setattr(app_module.time, "monotonic", lambda: 60.0 + real() - t0)  # the host was switched on a minute ago

    class C:
        db = Database(tmp_path / "w.sqlite")
        settings = Settings()
        weather_transport = None

    C.settings.data_dir = tmp_path
    monkeypatch.setattr(app_module.asyncio, "sleep", soon)

    async def go():
        t = asyncio.create_task(app_module._maintenance(C()))
        for _ in range(200):
            await soon(0)
            if calls:
                break
        t.cancel()

    asyncio.run(go())
    assert calls


# ---- S-15, S-17: firmware updates ----------------------------------------------------------------------------------

@pytest.fixture
def update(ready, device):
    """A verified image 9.9.9 and a controller that takes it."""
    app, c, m = ready
    device.caps.append("ota_v1")
    device.firmware_token = True
    firmware.store(app.state.ctx.db, app.state.ctx.settings.data_dir, controller_image(), "", None, "github", "v9.9.9", True)
    app.state.ctx.db.x("UPDATE firmware_images SET version='9.9.9'")
    body = {"image_id": app.state.ctx.db.one("SELECT id FROM firmware_images")["id"]}

    def send():
        return c.post(f"/api/devices/{DEV}/firmware", json=body)

    return app, c, m, send


def test_an_update_that_nobody_confirms_is_reported(update, device):
    _, _, m, send = update
    assert send().status_code == 202
    assert wait_for(lambda: m.fw_jobs[DEV]["state"] == "restarting")
    device.reachable = False
    m.fw_jobs[DEV]["started"] -= firmware.CONFIRM_TIMEOUT_S
    assert wait_for(lambda: m.fw_jobs[DEV]["error"] == "firmware_not_confirmed")
    # The network was the problem: the confirmation arrives later.
    device.reachable, device.boot_id, device.fw_version = True, "00000000000000b1", "9.9.9"
    device.add_event("info", 1790000060, code="ota_confirmed", detail="9.9.9")
    assert wait_for(lambda: m.fw_jobs[DEV]["state"] == "done", 8)


def test_two_clicks_send_the_firmware_once(update):
    _, _, m, send = update
    rest = m._rest[DEV]
    call = rest.call
    uploads = []

    async def slow(method, path, body=None, auth=True):
        await asyncio.sleep(0.15)
        return await call(method, path, body, auth)

    async def upload(*_a):
        uploads.append(1)
        await asyncio.sleep(0.5)
        return Reply(200, {"ok": True, "restarting": True, "version": "9.9.9"})

    rest.call, rest.upload = slow, upload
    out = []
    threads = [threading.Thread(target=lambda: out.append(send())) for _ in range(2)]
    [t.start() for t in threads]
    [t.join() for t in threads]
    assert sorted(r.status_code for r in out) == [202, 409]
    assert next(r for r in out if r.status_code == 409).json()["error"] == "update_in_progress"
    assert wait_for(lambda: m.fw_jobs[DEV]["state"] == "restarting") and len(uploads) == 1


def test_a_refused_update_can_be_repeated(update, device):
    _, _, m, send = update
    device.mode = "auto"
    assert send().json()["error"] == "device_not_idle" and DEV not in m.fw_jobs
    device.mode = "disarmed"
    assert send().status_code == 202


@pytest.mark.parametrize("way", ["confirmed", "rollback_event", "power_loss"])
def test_the_server_reports_how_the_trial_start_ended(update, device, way):
    app, c, m, send = update
    db = app.state.ctx.db
    m.s.rest_poll_s = 0.2
    old = device.fw_version
    assert send().status_code == 202
    assert wait_for(lambda: m.fw_jobs[DEV]["state"] == "restarting")
    device.boot_id, device.fw_version = "00000000000000b1", "9.9.9"
    device.add_event("boot", 1790000000)
    assert wait_for(lambda: m.device_row(DEV)["fw_version"] == "9.9.9")
    time.sleep(0.5)
    assert m.fw_jobs[DEV]["state"] == "restarting"  # running is not confirmed yet
    if way == "confirmed":
        device.add_event("info", 1790000060, code="ota_confirmed", detail="9.9.9")
    else:
        if way == "rollback_event":
            device.add_event("info", 1790000180, code="ota_rollback", detail="9.9.9")
        device.boot_id, device.fw_version = "00000000000000b2", old
        device.add_event("boot", 1790000181)
    m._last_sync.clear()  # the periodic sync brings the event
    want = ("done", "") if way == "confirmed" else ("failed", "firmware_rolled_back")
    assert wait_for(lambda: (m.fw_jobs[DEV]["state"], m.fw_jobs[DEV]["error"]) == want, 6), m.fw_jobs[DEV]
    n = db.one("SELECT COUNT(*) AS n FROM notifications WHERE code='firmware_rolled_back'")["n"]
    assert n == (0 if way == "confirmed" else 1)


# ---- S-21: a removed controller --------------------------------------------------------------------------------------

def test_a_removed_controller_does_not_come_back(ready, device):
    app, c, m = ready
    db = app.state.ctx.db
    rest = m._rest[DEV]
    orig = rest.call

    async def slow(method, path, body=None, auth=True):
        r = await orig(method, path, body, auth)
        await asyncio.sleep(0.8)
        return r

    rest.call = slow
    device.add_event("zone_started", 1790000000, zone_id=1, value=60)
    device.add_event("zone_stopped", 1790000060, zone_id=1, value=60, code="completed")
    published = []
    fanout = m.hub.publish
    m.hub.publish = lambda kind, data: (published.append((kind, data.get("device_id"))), fanout(kind, data))
    c.post(f"/api/devices/{DEV}/sync")
    time.sleep(0.5)
    threading.Thread(target=lambda: c.post(f"/api/devices/{DEV}/commands", json={"command": "arm", "mode": "manual"})).start()
    time.sleep(0.2)
    assert c.delete(f"/api/devices/{DEV}").status_code == 200
    time.sleep(2.5)
    after = published[max(i for i, x in enumerate(published) if x[0] == "device_removed") + 1:]
    assert ("device", DEV) not in after
    for table in ("events", "runs", "alarms", "history_gaps"):
        assert db.one(f"SELECT COUNT(*) AS n FROM {table}")["n"] == 0, table  # noqa: S608 - constant names
    assert not any((t.get_name() or "").endswith(DEV) for t in m._tasks)


# ---- F-11: zones removed on the controller ---------------------------------------------------------------------------

def test_a_zone_cleared_on_the_broker_disappears(ready):
    from test_protocol import _feed
    _, c, m = ready
    _feed(c, m, DEV, "zone/7/state", {"active": False, "output_state": "off"})
    _feed(c, m, DEV, "program/9/state", {"running": False})
    s = m.summary(DEV)
    assert 7 in [z["id"] for z in s["zones"]] and [p["id"] for p in s["programs"]] == [9]
    _feed(c, m, DEV, "zone/7/state", b"")
    _feed(c, m, DEV, "program/9/state", b"")
    s = m.summary(DEV)
    assert 7 not in [z["id"] for z in s["zones"]] and s["programs"] == []


# ---- S-23: divergence ------------------------------------------------------------------------------------------------

def test_a_local_stop_ends_the_expected_state(ready, device):
    _, c, m = ready
    c.post(f"/api/devices/{DEV}/commands", json={"command": "arm", "mode": "manual"})
    c.post(f"/api/devices/{DEV}/commands", json={"command": "zone_start", "object_id": 1, "duration_s": 600})
    assert m.rt[DEV].expected
    t = int(time.time())
    device.add_event("zone_stopped", t - 300, zone_id=1, value=1, code="completed")  # an earlier run
    device.add_event("zone_stopped", t - 5, zone_id=2, value=1, code="completed")  # another zone
    c.post(f"/api/devices/{DEV}/sync")
    time.sleep(0.6)
    assert m.rt[DEV].expected
    device.current = None
    device.add_event("zone_stopped", t + 1, zone_id=1, value=1, code="stopped")
    # Nobody asks for a sync: the server looks for the reason itself when the states differ.
    assert wait_for(lambda: m.rt[DEV].expected is None, 9)
    assert m.summary(DEV)["divergence"] is None


# ---- S-27: name ------------------------------------------------------------------------------------------------------

def test_a_new_token_keeps_the_name(ready):
    from conftest import TOKEN
    _, c, _ = ready
    c.patch(f"/api/devices/{DEV}", json={"name": "Ogród za domem"})
    r = c.post(f"/api/devices/{DEV}/adopt", json={"name": "", "rest_url": "http://gc-fake01.lan", "api_token": TOKEN})
    assert r.json()["device"]["name"] == "Ogród za domem"


