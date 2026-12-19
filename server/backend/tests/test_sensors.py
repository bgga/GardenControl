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


def brief(c, url):
    """The fields of server 0.6.0-rc.1, as an older page still reads them."""
    return [{k: s[k] for k in ("id", "name", "state", "mbar")} for s in c.get(url).json()["sensors"]]


def probe(value: float | None = 41.25, state="ok", quality="good", sid=2, **kw):
    r = {"id": sid, "name": "Soil", "type": "soil_moisture", "state": state, "current_ua": 10600, "age_ms": 400, "quality": quality,
         "unit": "% VWC", "decimals": 1, **kw}
    return {**r, "value": value} if value is not None else r


def test_parse_keeps_only_usable_readings():
    ok = sensors.parse({"sensors": [reading(), reading(None, state="open", sid=2)]})
    assert ok[1]["stored"] == 1610 and ok[1]["value"] == 1.61 and ok[1]["state"] == "ok"
    assert ok[2]["state"] == "open" and ok[2]["stored"] is None
    assert sensors.parse({}) == {} and sensors.parse({"sensors": {"id": 1}}) == {}
    bad = [None, {"id": 0, "state": "ok", "mbar": 1}, {"id": True, "state": "ok", "mbar": 1}, {"id": 3, "state": "?"},
           reading("1", sid=4), reading(10**9, sid=5), reading(None, sid=6)]
    assert sensors.parse({"sensors": bad}) == {}
    # a pressure sent with another state is not a measurement
    assert sensors.parse({"sensors": [reading(5, state="over")]})[1]["stored"] is None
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
    assert wait_for(lambda: brief(c, url) == [{"id": 1, "name": "Water", "state": "ok", "mbar": 1610}])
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
    assert wait_for(lambda: brief(c, url) == [{"id": 1, "name": "Water", "state": "no_link", "mbar": None}])
    gone = c.get(url).json()["sensors"][0]
    assert gone["value"] is None and gone["quality"] == "none" and abs(gone["at"] - time.time()) < 30  # when it was last seen
    now = int(time.time())
    assert c.get(f"{url}/sensors/1/history?t_from={now}&t_to={now - 5}").status_code == 422
    assert c.delete(url).status_code == 200
    assert app.state.ctx.db.q("SELECT * FROM sensor_minutes") == []
    assert app.state.ctx.db.q("SELECT * FROM sensor_series") == []


def test_configured_sensor_is_listed_before_the_first_reading(admin, device):
    _, c = admin
    device.config["sensors"] = [{"id": 2, "name": "Filter", "enabled": True}, {"id": 3, "name": "Off", "enabled": False}]
    assert adopt(c).status_code == 200
    assert wait_for(lambda: brief(c, "/api/devices/gc-fake01") == [{"id": 2, "name": "Filter", "state": "no_link", "mbar": None}])


def test_parse_any_quantity():
    r = sensors.parse({"sensors": [reading(unit="bar", value=1.61, quality="good", decimals=2), probe(-3.5), probe(None, "open", "none", sid=3),
                                   probe(100, "saturated", "limit", sid=4, alarm="high"), probe(None, "frozen", "none", sid=5),
                                   probe(7, "odd", "good", sid=6)]})
    assert (r[1]["stored"], r[1]["value"], r[1]["unit"], r[1]["decimals"]) == (1610, 1.61, "bar", 2)
    assert (r[2]["stored"], r[2]["value"], r[2]["unit"], r[2]["decimals"]) == (-3.5, -3.5, "% VWC", 1)
    assert r[3]["stored"] is None
    assert (r[4]["stored"], r[4]["quality"], r[4]["alarm"]) == (100, "limit", "high")
    assert r[5]["state"] == "frozen" and r[5]["stored"] is None  # a state of a later firmware, described by its quality
    assert r[6]["stored"] == 7
    bad = [probe(float("inf")), probe(True), probe("5"), probe(None), probe(1e9), probe(unit=""), probe(type="")]
    for b in bad:
        assert sensors.parse({"sensors": [b]}) == {}


def test_history_never_mixes_quantities_or_units(tmp_path):
    db = Database(tmp_path / "t.sqlite")

    def put_any(ts, zone=0, **kw):
        sensors.store(db, "gc-a", sensors.parse({"sensors": [probe(**{"sid": 1, **kw})]}), zone, ts)

    put(db, 3000, T0 + 5)
    put_any(T0 + 20, value=40.5)  # the same minute, after the sensor was changed to a soil probe
    put_any(T0 + 30, value=41.0, zone=2)
    put_any(T0 + 70, value=100, state="saturated", quality="limit")
    put_any(T0 + 130, value=12.0, type="generic_linear", unit="ppm")
    put_any(T0 + 190, value=0.5, type="generic_linear", unit="%")

    def points(**kw):
        return sensors.history(db, "gc-a", 1, T0, T0 + 3600, ZONES, **kw)

    soil = points(current=("soil_moisture", "% VWC"))
    assert soil["points"] == [[T0, 40.75, 40.5, 41.0], [T0 + 60, 100, 100, 100]] and soil["limited"] == [T0 + 60]
    assert (soil["type"], soil["unit"], soil["per_unit"]) == ("soil_moisture", "% VWC", 1)
    assert [(z["zone_id"], z["avg"]) for z in soil["zones"]] == [(0, 70.25), (2, 41.0)]
    water = points(current=("pressure", "bar"))
    assert water["points"] == [[T0, 3000, 3000, 3000]] and water["per_unit"] == 1000
    assert [(s["type"], s["unit"]) for s in water["series"]] == [("generic_linear", "%"), ("generic_linear", "ppm"), ("soil_moisture", "% VWC"), ("pressure", "bar")]
    assert points(series_id=water["series"][1]["id"])["points"] == [[T0 + 120, 12.0, 12.0, 12.0]]
    assert points()["unit"] == "%"  # nothing known about the present type: the newest one
    nothing = points(current=("ph", "pH"))
    assert nothing["points"] == [] and nothing["unit"] == "pH" and len(nothing["series"]) == 4
    assert points(series_id=999)["points"] == []
    sensors.prune(db, T0 + sensors.KEEP_DAYS * 86400 + 60)
    assert len(points()["series"]) == 3
    sensors.forget(db, "gc-a")
    assert db.q("SELECT * FROM sensor_minutes") == []
    db.close()


def test_migration_keeps_the_recorded_pressure(tmp_path, monkeypatch):
    """A database of server 0.6.0-rc.1 (schema 3) with readings, opened by this server."""
    path = tmp_path / "old.sqlite"
    monkeypatch.setattr("gcserver.db.SCHEMA_VERSION", 3)
    old = Database(path)
    rows = [("gc-a", 1, T0, 0, 12, 36120, 2990, 3040), ("gc-a", 1, T0, 2, 3, 6000, 1900, 2100), ("gc-a", 1, T0 + 60, 2, 12, 24120, 2000, 2020),
            ("gc-a", 3, T0, 0, 1, -5, -5, -5), ("gc-b", 1, T0, 0, 2, 3221, 1610, 1611)]
    for r in rows:
        old.x("INSERT INTO sensor_minutes(device_id,sensor_id,ts,zone_id,n,sum_mbar,min_mbar,max_mbar) VALUES(?,?,?,?,?,?,?,?)", r)
    old.close()
    monkeypatch.undo()
    db = Database(path)
    assert db.one("PRAGMA user_version")[0] == 4
    got = db.q("""SELECT device_id, sensor_id, ts, zone_id, n, sum, min, max FROM sensor_minutes JOIN sensor_series ON id=series_id
                  ORDER BY device_id, sensor_id, ts, zone_id""")
    assert [tuple(r) for r in got] == rows
    assert db.q("SELECT 1 FROM sensor_minutes WHERE n_limit<>0") == []
    h = sensors.history(db, "gc-a", 1, T0, T0 + 3600, ZONES, ("pressure", "bar"))
    assert h["points"] == [[T0, 2808, 1900, 3040], [T0 + 60, 2010, 2000, 2020]]
    put(db, 2500, T0 + 65, zone=2)  # and the series goes on
    h = sensors.history(db, "gc-a", 1, T0, T0 + 3600, ZONES, ("pressure", "bar"))
    assert h["points"][1] == [T0 + 60, 2048, 2000, 2500] and len(h["series"]) == 1
    db.close()


def test_any_sensor_live_with_its_zones(admin, device):
    _, c = admin
    url = "/api/devices/gc-fake01"
    soil = {"id": 2, "name": "Soil", "enabled": True, "type": "soil_moisture", "module": 2, "channel": 2, "value_4ma": 0, "value_20ma": 100,
            "offset": 0, "unit": "% VWC", "zones": [1]}
    device.config["sensor_schema"] = 2
    device.config["sensors"] = [soil]
    assert adopt(c).status_code == 200
    device.sensors = [probe()]
    device.mode, device.current = "manual", {"zone_id": 2, "program_id": 0, "remaining_s": 60}
    assert wait_for(lambda: c.get(url).json()["sensors"] and c.get(url).json()["sensors"][0]["value"] == 41.25)
    s = c.get(url).json()["sensors"][0]
    # Assigned to zone 1, while zone 2 waters: two different things.
    assert s["zones"] == [{"id": 1, "name": "Front"}] and s["mbar"] is None and s["unit"] == "% VWC" and s["quality"] == "good"
    assert wait_for(lambda: [z["zone_id"] for z in c.get(f"{url}/sensors/2/history").json()["zones"]] == [2])
    h = c.get(f"{url}/sensors/2/history").json()
    assert (h["type"], h["unit"], h["per_unit"], h["points"][0][1]) == ("soil_moisture", "% VWC", 1, 41.25)
    device.sensors = [probe(100, "saturated", "limit", alarm="high")]
    assert wait_for(lambda: c.get(url).json()["sensors"][0]["quality"] == "limit")
    assert c.get(url).json()["sensors"][0]["alarm"] == "high"
    device.sensors = [probe(None, "offline", "none", alarm="high")]
    assert wait_for(lambda: c.get(url).json()["sensors"][0]["state"] == "offline")
    s = c.get(url).json()["sensors"][0]
    assert s["value"] is None and s["alarm"] == "high"  # silence does not end an alarm


def test_draft_with_sensor_mistakes_is_refused(admin, device):
    _, c = admin
    url = "/api/devices/gc-fake01/config"
    device.config["rs485"] = {"enabled": True, "modules": [{"address": 2, "name": "M", "type": "analog8"}]}
    assert adopt(c).status_code == 200
    assert wait_for(lambda: c.get(url).json()["reported"]["config"] is not None)
    base = c.get(url).json()["reported"]
    ok = {"id": 1, "name": "Soil", "type": "soil_moisture", "module": 2, "channel": 1, "value_4ma": 0, "value_20ma": 100, "unit": "% VWC", "zones": [1]}

    def save(*lst):
        return c.put(f"{url}/draft", json={"base_revision": base["revision"], "config": {**base["config"], "sensors": list(lst)}})

    def codes(*lst):
        r = save(*lst)
        assert r.status_code == 422 and r.json()["error"] == "invalid_draft"
        return [(f["path"], f["code"]) for f in r.json()["fields"]]

    assert codes(ok, {**ok, "id": 2}) == [("sensors[1].channel", "duplicate")]
    assert codes({**ok, "module": 9}) == [("sensors[0].module", "unknown_ref")]
    assert codes({**ok, "value_20ma": 0}) == [("sensors[0].value_20ma", "equal_ends")]
    assert codes({**ok, "value_20ma": -5}) == [("sensors[0].value_20ma", "descending")]
    assert codes({**ok, "value_4ma": None}) == [("sensors[0].value_4ma", "required")]
    assert codes({**ok, "zones": [1, 99]}) == [("sensors[0].zones", "unknown_ref")]
    assert codes({**ok, "type": "generic_linear", "unit": ""}) == [("sensors[0].unit", "required")]
    assert codes({**ok, "alarm_low": 5, "alarm_high": 5}) == [("sensors[0].alarm_high", "below_low")]
    assert codes({"id": 1, "name": "P", "type": "pressure", "module": 2, "channel": 1, "max_mbar": 50}) == [("sensors[0].max_mbar", "range")]
    assert codes(5, {"module": [], "channel": {}, "zones": [[]]})[0] == ("sensors[0]", "type")
    assert ("sensors", "too_many") in codes(*[{**ok, "id": i + 1, "channel": i % 8 + 1} for i in range(9)])  # no limit reported: an old firmware
    assert save(ok, {**ok, "id": 2, "channel": 2, "type": "generic_linear", "unit": "ppm", "value_20ma": -5}).status_code == 200
