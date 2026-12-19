"""Sensor readings of a controller: ingestion from GET status, storage per minute and zone, chart data (ADR-055)."""
import time

from conftest import adopt, wait_for
from gcserver import sensors
from gcserver.db import Database

T0 = 1_800_000_000 - 1_800_000_000 % 86400
ZONES = {1: "Front", 2: "Back"}


def reading(mbar=1610, state="ok", age_ms=500, sid=1, **kw):
    r = {"id": sid, "name": "Water", "type": "pressure", "state": state, "current_ua": 5610, "age_ms": age_ms, **kw}
    return {**r, "mbar": mbar} if mbar is not None else r


def put(db, mbar, ts, zone=0, **kw):
    sensors.store(db, "gc-a", sensors.parse({"sensors": [reading(mbar, **kw)]}), zone, ts)


def test_parse_keeps_only_usable_readings():
    ok = sensors.parse({"sensors": [reading(), reading(None, state="open", sid=2)]})
    assert ok[1]["mbar"] == 1610 and ok[1]["state"] == "ok"
    assert ok[2]["state"] == "open" and ok[2]["mbar"] is None
    assert sensors.parse({}) == {} and sensors.parse({"sensors": {"id": 1}}) == {}
    bad = [None, {"id": 0, "state": "ok", "mbar": 1}, {"id": True, "state": "ok", "mbar": 1}, {"id": 3, "state": "?"},
           reading("1", sid=4), reading(10**9, sid=5), reading(None, sid=6)]
    assert sensors.parse({"sensors": bad}) == {}
    # a pressure sent with another state is not a measurement
    assert sensors.parse({"sensors": [reading(5, state="over")]})[1]["mbar"] is None
    assert len(sensors.parse({"sensors": [reading(sid=i) for i in range(1, 20)]})) == sensors.MAX_SENSORS


def test_watering_zone_only_while_the_valve_is_open():
    cur = {"zone_id": 2, "remaining_s": 5}
    assert sensors.watering_zone({"phase": "watering", "current": cur}) == 2
    assert sensors.watering_zone({"phase": "preopen", "current": cur}) == 0
    assert sensors.watering_zone({"phase": "idle", "current": None}) == 0


def test_minutes_zones_and_gaps(tmp_path):
    db = Database(tmp_path / "t.sqlite")
    put(db, 3000, T0 + 5)
    put(db, 3100, T0 + 10)
    put(db, 2000, T0 + 20, zone=1)
    put(db, 2200, T0 + 70, zone=1)
    put(db, 1800, T0 + 110, zone=2)
    put(db, 1700, T0 + 130, zone=2)
    put(db, 3050, T0 + 600)  # nothing between: a gap, not zeros
    put(db, 9999, T0 + 660, age_ms=sensors.MAX_AGE_MS + 1)  # stale: the module does not answer
    h = sensors.history(db, "gc-a", 1, T0, T0 + 3600, ZONES)
    assert h["step"] == 60
    assert h["points"] == [[T0, 2700, 2000, 3100], [T0 + 60, 2000, 1800, 2200], [T0 + 120, 1700, 1700, 1700],
                           [T0 + 600, 3050, 3050, 3050]]
    assert [(z["zone_id"], z["name"], z["avg"], z["min"], z["max"], z["minutes"]) for z in h["zones"]] == [
        (0, "", 3050, 3000, 3100, 2), (1, "Front", 2100, 2000, 2200, 2), (2, "Back", 1750, 1700, 1800, 2)]
    assert [(b["name"], b["from"] - T0, b["to"] - T0) for b in h["watering"]] == [("Front", 0, 120), ("Back", 120, 180)]
    assert sensors.history(db, "gc-a", 2, T0, T0 + 3600, ZONES)["points"] == []
    db.close()


def test_long_ranges_are_aggregated_and_old_minutes_pruned(tmp_path):
    db = Database(tmp_path / "t.sqlite")
    for i in range(0, 180):
        put(db, 1000 + i, T0 + i * 60)
    day = sensors.history(db, "gc-a", 1, T0, T0 + 86400, ZONES)
    assert day["step"] == 300 and len(day["points"]) == 36 and day["points"][0] == [T0, 1002, 1000, 1004]
    for days in (7, 30, 365):
        h = sensors.history(db, "gc-a", 1, T0, T0 + days * 86400, ZONES)
        assert days * 86400 / h["step"] <= sensors.MAX_POINTS
        assert min(p[2] for p in h["points"]) == 1000 and max(p[3] for p in h["points"]) == 1179
    sensors.prune(db, T0 + sensors.KEEP_DAYS * 86400 + 120)
    assert sensors.history(db, "gc-a", 1, T0, T0 + 600, ZONES)["points"][0][0] == T0 + 120
    db.close()


def test_live_reading_history_and_lost_link(admin, device, monkeypatch):
    app, c = admin
    url = "/api/devices/gc-fake01"
    assert c.get(f"{url}/sensors/1/history").status_code == 404
    assert adopt(c).status_code == 200
    assert c.get(url).json()["sensors"] == []  # older firmware or no sensor
    device.sensors = [reading()]
    assert wait_for(lambda: c.get(url).json()["sensors"] == [{"id": 1, "name": "Water", "state": "ok", "mbar": 1610}])
    device.mode, device.current = "manual", {"zone_id": 1, "program_id": 0, "remaining_s": 60}
    device.sensors = [reading(1200)]
    assert wait_for(lambda: any(z["zone_id"] == 1 for z in c.get(f"{url}/sensors/1/history").json()["zones"]))
    zones = {z["zone_id"]: z for z in c.get(f"{url}/sensors/1/history").json()["zones"]}
    assert zones[0]["avg"] == 1610 and zones[1]["name"] == "Front" and zones[1]["min"] == 1200
    device.sensors = [reading(None, state="open")]
    assert wait_for(lambda: c.get(url).json()["sensors"][0]["state"] == "open")
    assert c.get(url).json()["sensors"][0]["mbar"] is None
    # The link is gone: the last value must not look current, the configured sensor stays listed.
    device.sensors = [reading()]
    assert wait_for(lambda: c.get(url).json()["sensors"][0]["state"] == "ok")
    monkeypatch.setattr("gcserver.manager.SENSOR_STALE_S", 0.3)
    device.reachable = False
    assert wait_for(lambda: c.get(url).json()["sensors"] == [{"id": 1, "name": "Water", "state": "no_link", "mbar": None}])
    now = int(time.time())
    assert c.get(f"{url}/sensors/1/history?t_from={now}&t_to={now - 5}").status_code == 422
    assert c.delete(url).status_code == 200
    assert app.state.ctx.db.q("SELECT * FROM sensor_minutes") == []


def test_configured_sensor_is_listed_before_the_first_reading(admin, device):
    _, c = admin
    device.config["sensors"] = [{"id": 2, "name": "Filter", "enabled": True}, {"id": 3, "name": "Off", "enabled": False}]
    assert adopt(c).status_code == 200
    assert wait_for(lambda: c.get("/api/devices/gc-fake01").json()["sensors"] ==
                    [{"id": 2, "name": "Filter", "state": "no_link", "mbar": None}])
