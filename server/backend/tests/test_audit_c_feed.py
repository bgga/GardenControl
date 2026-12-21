"""Regression tests for the audit of server 0.6.0-rc.2 (docs/AUDIT_0.6.0-rc.6.md), stage 5: live feed, files of an older
version and long queries. Every test failed before its fix."""
import asyncio
import sqlite3
import threading
import time

from conftest import adopt, wait_for
from fastapi.testclient import TestClient
from gcserver import sensors, stats
from gcserver.app import create_app
from gcserver.db import Database, Reader
from gcserver.hub import Hub
from gcserver.settings import Settings

DEV = "gc-fake01"


def test_a_client_that_cannot_keep_up_is_told_to_reconnect():  # S-20
    async def go():
        h = Hub()
        slow, fast = h.subscribe(), h.subscribe()
        for i in range(Hub.QUEUE + 1):
            h.publish("device", i)
            await fast.get()
        assert await slow.get() is None and slow.empty()
        assert h.clients == 1

    asyncio.run(go())


def test_a_missing_script_is_not_answered_with_the_page(tmp_path):  # S-9
    static = tmp_path / "static"
    (static / "assets").mkdir(parents=True)
    (static / "index.html").write_text("<html>new</html>")
    s = Settings()
    s.data_dir, s.static_dir = tmp_path / "data", static
    with TestClient(create_app(s, background=False), base_url="http://testserver") as tc:
        r = tc.get("/assets/Stats-OLDHASH.js")
        assert r.status_code == 404 and "html" not in r.headers["content-type"] and r.headers["cache-control"] == "no-store"
        assert tc.get("/history").text == "<html>new</html>"  # pages of the application still open


def test_long_queries_do_not_stop_the_server(admin, monkeypatch):  # S-22
    app, c = admin
    assert adopt(c).status_code == 200
    used = []

    def slow(db, *_a):
        used.append(db)
        time.sleep(0.8)
        return {}

    monkeypatch.setattr(sensors, "history", slow)
    monkeypatch.setattr(stats, "stats", slow)
    for path in (f"/api/devices/{DEV}/sensors/1/history", "/api/stats"):
        t = threading.Thread(target=lambda p=path: c.get(p))
        t.start()
        time.sleep(0.2)
        t0 = time.monotonic()
        assert c.get("/api/devices").status_code == 200  # needs the database too
        assert time.monotonic() - t0 < 0.4, path
        t.join()
    assert len(used) == 2 and all(isinstance(db, Reader) for db in used)


def test_reader_sees_the_data_and_cannot_write(tmp_path):
    db = Database(tmp_path / "a.sqlite")
    db.set_setting("currency", "EUR")
    with db.reader() as r:
        assert r.get_setting("currency") == "EUR"
        try:
            r.q("DELETE FROM settings")
        except sqlite3.OperationalError as e:
            assert "readonly" in str(e)
        else:
            raise AssertionError("the reader wrote to the database")


def test_history_and_cleanup_use_an_index(tmp_path):
    db = Database(tmp_path / "a.sqlite")
    plan = " ".join(r[3] for r in db.q("EXPLAIN QUERY PLAN SELECT * FROM events ORDER BY COALESCE(utc, received_at) DESC, "
                                       "seq DESC LIMIT 100"))
    assert "events_by_time" in plan and "TEMP B-TREE" not in plan
    seen = []
    db.x("INSERT INTO sensor_series(id,device_id,sensor_id,type,unit) VALUES(1,'gc-a',1,'pressure','bar')")
    db.x("INSERT INTO sensor_minutes(series_id,ts,n,sum,min,max) VALUES(1,60,1,1,1,1),(1,1790000000,1,1,1,1)")
    db.conn.set_trace_callback(seen.append)
    sensors.prune(db, 1790000060)
    db.conn.set_trace_callback(None)
    assert [r["ts"] for r in db.q("SELECT ts FROM sensor_minutes")] == [1790000000]
    for sql in (q for q in seen if q.startswith("DELETE FROM sensor_minutes")):
        assert all("SCAN" not in r[3] for r in db.q("EXPLAIN QUERY PLAN " + sql)), sql


def test_pages_hear_about_every_change_of_the_alarms(admin, device):  # S-28
    app, c = admin
    assert adopt(c).status_code == 200
    m = app.state.ctx.manager
    heard = []
    fanout = m.hub.publish
    m.hub.publish = lambda kind, data: (heard.append(kind), fanout(kind, data))
    alarm = {"id": 1, "code": "input_read_failed", "severity": "warning", "active": True, "acked": False, "raised_utc": 1790000000}

    def changed(expected):
        ok = wait_for(lambda: heard.count("alarms") == expected)
        time.sleep(0.6)  # several polls without a change
        return ok and heard.count("alarms") == expected

    device.alarms = [alarm]
    assert changed(1)
    device.alarms = [{**alarm, "acked": True}]  # acknowledged in the controller's own panel: no notification
    assert changed(2)
    device.alarms = []
    assert changed(3)
