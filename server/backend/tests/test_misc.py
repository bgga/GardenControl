import json
import sqlite3
import struct
from datetime import date, datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

import httpx
import pytest

from conftest import adopt
from gcserver import stats, weather
from gcserver.db import Database

ROOT = Path(__file__).resolve().parents[3]


def test_stats_water_and_cost(tmp_path):
    db = Database(tmp_path / "t.sqlite")
    db.x("INSERT INTO devices(device_id,name,adopted,first_seen,reported_config) VALUES('gc-a','A',1,0,?)",
         (json.dumps({"zones": [{"id": 1, "name": "Lawn"}, {"id": 2, "name": "Beds"}]}),))
    t = 1_800_000_000
    for i, (z, sec, reason) in enumerate(((1, 600, "completed"), (1, 300, "stop_all"), (2, 120, "completed"))):
        db.x("INSERT INTO runs(device_id,epoch,stop_seq,zone_id,ended_utc,actual_s,reason) VALUES('gc-a',0,?,?,?,?,?)",
             (i + 1, z, t + i * 3600, sec, reason))
    db.x("INSERT INTO zone_meta(device_id,zone_id,flow_lpm) VALUES('gc-a',1,12.0)")
    db.set_setting("water_price_per_m3", 10.0)
    s = stats.stats(db, t - 10, t + 86400, "day", None, "Europe/Warsaw")
    lawn = [z for z in s["zones"] if z["zone_id"] == 1][0]
    beds = [z for z in s["zones"] if z["zone_id"] == 2][0]
    assert lawn["seconds"] == 900 and lawn["liters"] == 180.0 and lawn["cost"] == 1.8 and lawn["stopped_early"] == 1
    # No flow rate configured: no invented numbers.
    assert beds["liters"] is None and beds["cost"] is None and s["missing_flow"] == ["gc-a:2"]
    assert s["totals"]["liters_complete"] is False and s["totals"]["runs"] == 3


def test_calendar_dst_and_duration(tmp_path):
    db = Database(tmp_path / "t.sqlite")
    cfg = {"adjust_pct": 50, "limits": {"gap_s": 2}, "master": {"enabled": True, "lead_s": 1, "lag_s": 1},
           "time": {"tz_name": "Europe/Warsaw"},
           "zones": [{"id": 1, "max_s": 600, "enabled": True}, {"id": 2, "max_s": 100, "enabled": True}],
           "programs": [{"id": 1, "name": "Night", "enabled": True, "weekdays": [7], "start_times": ["02:30", "06:00"],
                         "steps": [{"zone_id": 1, "duration_s": 600}, {"zone_id": 2, "duration_s": 600}]},
                        {"id": 2, "name": "Off", "enabled": False, "weekdays": [7], "start_times": ["07:00"], "steps": []}]}
    db.x("INSERT INTO devices(device_id,name,adopted,first_seen,reported_config) VALUES('gc-a','A',1,0,?)",
         (json.dumps(cfg),))
    tz = ZoneInfo("Europe/Warsaw")
    start = int(datetime(2027, 3, 27, tzinfo=tz).timestamp())  # Sunday 2027-03-28: spring forward at 02:00
    cal = stats.calendar(db, start, start + 3 * 86400, None)
    sunday = [p for p in cal["planned"] if p["local"].startswith("2027-03-28")]
    assert [p["skipped_dst"] for p in sunday] == [True, False]  # 02:30 does not exist that night
    assert all(p["program_id"] == 1 for p in cal["planned"])
    # (600*50% = 300) + min(300, 100) + gap 2 + master 1+1
    assert sunday[1]["duration_s"] == 300 + 100 + 2 + 2


def test_calendar_day_rules_and_season():
    """Same cases as tests/test_schedule_rules.cpp in the controller core."""
    def days(prog: dict, first: date, n: int) -> list[str]:
        return [d.isoformat()[5:] for d in (first + timedelta(days=i) for i in range(n)) if stats.runs_on(prog, d)]

    june = date(2026, 6, 1)
    every3 = {"day_rule": "interval", "interval_days": 3, "interval_start": "2026-06-02", "weekdays": []}
    assert days(every3, june, 9) == ["06-02", "06-05", "06-08"]
    assert days({"day_rule": "odd"}, date(2026, 7, 30), 4) == ["07-31", "08-01"]
    assert days({"day_rule": "even"}, june, 4) == ["06-02", "06-04"]
    daily = {"weekdays": [1, 2, 3, 4, 5, 6, 7]}
    assert len(days({**daily, "season_from": "05-01", "season_to": "09-30"}, date(2027, 1, 1), 365)) == 153
    winter = days({**daily, "season_from": "11-01", "season_to": "02-28"}, date(2027, 1, 1), 365)
    assert len(winter) == 120 and "02-28" in winter and "03-01" not in winter and "11-01" in winter
    assert days({"weekdays": [1]}, june, 8) == ["06-01", "06-08"]  # firmware before 0.5.0-rc.6
    assert days({"day_rule": "interval", "interval_days": 2, "interval_start": ""}, june, 9) == []


def test_program_seconds_monthly_zone_adjust_and_cycles():
    cfg = {"adjust_pct": 100, "adjust_monthly": {"enabled": True, "pct": [100] * 5 + [150] + [100] * 6},
           "limits": {"gap_s": 2}, "zones": [{"id": 1, "max_s": 300, "adjust_pct": 50}, {"id": 2, "max_s": 300}]}
    prog = {"steps": [{"zone_id": 1, "duration_s": 60}, {"zone_id": 2, "duration_s": 120}]}
    assert stats.program_seconds(cfg, prog, 6) == 45 + 2 + 180
    assert stats.program_seconds(cfg, prog, 7) == 30 + 2 + 120
    cfg["zones"][1]["cycle_s"] = 60  # June: 180 s in 3 cycles, a gap before each
    assert stats.program_seconds(cfg, prog, 6) == 45 + 180 + 3 * 2
    cfg["adjust_monthly"]["enabled"] = False
    assert stats.program_seconds(cfg, prog, 6) == 30 + 120 + 2 * 2


def test_weather_suggestion_and_fetch(tmp_path):
    c = dict(weather.DEFAULTS)
    daily = {"et0_fao_evapotranspiration": [5.0], "precipitation_sum": [1.0], "temperature_2m_min": [12.0]}
    assert weather.suggestion({"daily": daily}, c) == {"adjust_pct": 100, "reason": "et0", "et0_mm": 5.0, "rain_mm": 1.0}
    assert weather.suggestion({"daily": {**daily, "precipitation_sum": [8.0]}}, c)["adjust_pct"] == 0
    assert weather.suggestion({"daily": {**daily, "temperature_2m_min": [0.5]}}, c)["reason"] == "frost_risk"
    assert weather.suggestion({}, c)["adjust_pct"] is None
    db = Database(tmp_path / "w.sqlite")
    seen = []

    def handler(req):
        seen.append(str(req.url))
        return httpx.Response(200, json={"daily": daily, "daily_units": {}})

    import asyncio
    assert asyncio.run(weather.fetch(db, httpx.MockTransport(handler))) == {"enabled": False}
    assert seen == []  # disabled by default: no outbound request
    db.set_setting("weather", {"enabled": True, "latitude": 52.2, "longitude": 21.0})
    out = asyncio.run(weather.fetch(db, httpx.MockTransport(handler)))
    assert out["suggestion"]["adjust_pct"] == 100 and "latitude=52.2" in seen[0]


def test_backup_without_secrets_and_restore_validation(admin, device, tmp_path):
    app, c = admin
    assert adopt(c).status_code == 200
    r = c.post("/api/backups?secrets=0")
    assert r.status_code == 200
    name = r.json()["name"]
    data = c.get(f"/api/backups/{name}").content
    p = tmp_path / "b.sqlite"
    p.write_bytes(data)
    con = sqlite3.connect(p)
    assert con.execute("SELECT api_token FROM devices").fetchone()[0] == ""
    assert con.execute("SELECT COUNT(*) FROM sessions").fetchone()[0] == 0
    con.close()
    assert c.get("/api/backups/..%2Fgcserver.sqlite").status_code == 404
    r = c.post("/api/backups/restore", content=b"not a database" * 10, headers={"Content-Type": "application/octet-stream"})
    assert r.status_code == 422 and r.json()["error"] == "not_sqlite"
    r = c.post("/api/backups/restore", content=data, headers={"Content-Type": "application/octet-stream"})
    assert r.status_code == 200 and r.json()["restart_required"]
    assert c.get("/api/backups").json()["restore_pending"] is True


def _fake_image(version=b"9.9.9", project=b"gardencontrol", chip=9) -> bytes:
    hdr = bytearray(32)
    hdr[0] = 0xE9
    hdr[12] = chip
    desc = bytearray(256)
    struct.pack_into("<I", desc, 0, 0xABCD5432)
    desc[16:16 + len(version)] = version
    desc[48:48 + len(project)] = project
    return bytes(hdr + desc)


def test_firmware_registry(admin):
    app, c = admin
    real = ROOT / "dist/0.2.0/controller/gardencontrol-controller-0.2.0.bin"
    data = real.read_bytes() if real.exists() else _fake_image()
    r = c.post("/api/firmware?notes=test", content=data, headers={"Content-Type": "application/octet-stream"})
    assert r.status_code == 200, r.text
    assert r.json()["project"] == "gardencontrol"
    assert c.post("/api/firmware", content=_fake_image(project=b"other"),
                  headers={"Content-Type": "application/octet-stream"}).json()["error"] == "wrong_project"
    assert c.post("/api/firmware", content=_fake_image(chip=0),
                  headers={"Content-Type": "application/octet-stream"}).json()["error"] == "wrong_chip"
    assert c.post("/api/firmware", content=b"\x00" * 1000,
                  headers={"Content-Type": "application/octet-stream"}).json()["error"] == "not_esp_image"
    lst = c.get("/api/firmware").json()
    assert lst["ota_available"] is True and len(lst["images"]) == 1
    assert lst["images"][0]["verified"] == 0 and lst["images"][0]["source"] == "upload"


def test_zone_history_sums_the_last_day_and_the_week(tmp_path):
    db = Database(tmp_path / "t.sqlite")
    tz = ZoneInfo("Europe/Warsaw")
    at = lambda *a: int(datetime(*a, tzinfo=tz).timestamp())  # noqa: E731
    runs = [(1, at(2026, 12, 17, 0, 10), 100), (1, at(2026, 12, 17, 10, 5), 200),  # two cycles of the last day
            (1, at(2026, 12, 16, 23, 50), 400),  # the local day before, the same UTC day as 00:10
            (1, at(2026, 12, 1, 8, 0), 900),  # older than a week
            (2, at(2026, 11, 1, 8, 0), 300), (3, at(2026, 12, 17, 9, 0), 0)]  # zone 3 never really watered
    for i, (zone, ended, secs) in enumerate(runs):
        db.x("INSERT INTO runs(device_id,stop_seq,zone_id,ended_utc,actual_s) VALUES('gc-a',?,?,?,?)", (i, zone, ended, secs))
    h = stats.zone_history(db, "gc-a", tz, at(2026, 12, 17, 12, 0))
    assert h == {1: {"last_utc": at(2026, 12, 17, 10, 5), "last_day_s": 300, "week_s": 700},
                 2: {"last_utc": at(2026, 11, 1, 8, 0), "last_day_s": 300, "week_s": 0}}


def test_zone_next_takes_the_nearest_reported_start():
    cfg = {"adjust_pct": 100, "adjust_monthly": {"enabled": True, "pct": [100] * 11 + [50]}, "time": {"tz_name": "Europe/Warsaw"},
           "zones": [{"id": i, "max_s": 1800, "enabled": i != 3} for i in (1, 2, 3, 4)],
           "programs": [
               {"id": 1, "name": "Late", "enabled": True, "steps": [{"zone_id": 1, "duration_s": 600}, {"zone_id": 3, "duration_s": 600}]},
               {"id": 2, "name": "Soon", "enabled": True, "steps": [{"zone_id": 1, "duration_s": 100}]},
               {"id": 3, "name": "Off", "enabled": False, "steps": [{"zone_id": 4, "duration_s": 100}]},
               {"id": 4, "name": "Unknown", "enabled": True, "steps": [{"zone_id": 1, "duration_s": 60}, {"zone_id": 2, "duration_s": 60}]}]}
    # Program 1 starts at 23:30 UTC on 31 December, which is January for the controller.
    nxt = stats.zone_next(cfg, {1: "2026-12-31T23:30:00Z", 2: "2026-12-18T05:20:00Z", 4: None})
    assert nxt == {1: {"utc": 1797571200, "program": "Soon", "seconds": 50}, 2: {"utc": None, "program": "Unknown", "seconds": nxt[2]["seconds"]}}
    only = stats.zone_next(cfg, {1: "2026-12-31T23:30:00Z"})
    assert only[1]["program"] == "Late" and only[1]["seconds"] == 600


def test_map_lists_zone_information(admin):
    app, c = admin
    db = app.state.ctx.db
    cfg = {"zones": [{"id": 1, "name": "Lawn", "max_s": 600, "enabled": True}], "programs": []}
    db.x("INSERT INTO devices(device_id,name,adopted,first_seen,reported_config) VALUES('gc-a','A',1,0,?)", (json.dumps(cfg),))
    db.x("INSERT INTO zone_meta(device_id,zone_id,flow_lpm,area_m2) VALUES('gc-a',1,12.5,40)")
    db.x("INSERT INTO devices(device_id,name,adopted,first_seen,reported_config) VALUES('gc-b','B',1,0,NULL)")
    zones = c.get("/api/map").json()["zones"]
    assert zones == [{"device_id": "gc-a", "zone_id": 1, "name": "Lawn", "enabled": True, "color": None, "flow_lpm": 12.5,
                      "area_m2": 40.0, "history": None, "next": None, "map_points": None}]


def test_map_upload_rejects_svg_and_mismatch(admin):
    app, c = admin
    png = b"\x89PNG\r\n\x1a\n" + b"\x00" * 100
    assert c.put("/api/map/image", content=png, headers={"Content-Type": "image/png"}).status_code == 200
    assert c.get("/api/map/image").content == png
    assert c.put("/api/map/image", content=b"<svg/>", headers={"Content-Type": "image/svg+xml"}).status_code == 415
    assert c.put("/api/map/image", content=b"GIF89a", headers={"Content-Type": "image/png"}).status_code == 422


def test_settings_validation(admin):
    app, c = admin
    base = c.get("/api/settings").json()
    assert base["weather"]["enabled"] is False
    ok = c.put("/api/settings", json={**base, "water_price_per_m3": 12.5})
    assert ok.status_code == 200 and ok.json()["water_price_per_m3"] == 12.5
    assert c.put("/api/settings", json={**base, "timezone": "Mars/Base"}).status_code == 422
    assert c.put("/api/settings", json={**base, "weather": {"enabled": True}}).status_code == 422
    assert c.put("/api/settings", json={**base, "notifications": {"webhook_url": "file:///etc/passwd"}}).status_code == 422


def test_websocket_hello_and_origin(admin, device):
    app, c = admin
    with c.tc.websocket_connect("/api/ws", headers={"Origin": "http://testserver"}) as ws:
        msg = ws.receive_json()
        assert msg["type"] == "hello" and msg["data"]["devices"] == []
        adopt(c)
        types = set()
        for _ in range(10):
            types.add(ws.receive_json()["type"])
            if "device" in types:
                break
        assert "device" in types
    from starlette.websockets import WebSocketDisconnect
    with pytest.raises(WebSocketDisconnect):
        with c.tc.websocket_connect("/api/ws", headers={"Origin": "http://evil.example"}) as ws:
            ws.receive_json()


def test_version_lookup_in_repo_layout_uses_server_version(tmp_path):
    """In the repository the server reports server/VERSION, never the firmware's root VERSION (ADR-038)."""
    import os
    import subprocess
    import sys
    pkg = tmp_path / "server" / "backend" / "gcserver"
    pkg.mkdir(parents=True)
    src = Path(__file__).resolve().parents[1] / "gcserver" / "__init__.py"
    (pkg / "__init__.py").write_text(src.read_text())
    (tmp_path / "VERSION").write_text("1.0.0-firmware\n")
    (tmp_path / "server" / "VERSION").write_text("2.0.0-server\n")
    run_env = {k: v for k, v in os.environ.items() if k not in ("GC_VERSION", "PYTHONPATH")}
    code = f"import sys; sys.path.insert(0, {str(pkg.parent)!r}); import gcserver; print(gcserver.__version__)"
    out = subprocess.run([sys.executable, "-I", "-c", code],
                         cwd=tmp_path, env=run_env, capture_output=True, text=True, timeout=30)
    assert out.returncode == 0, out.stderr
    assert out.stdout.strip() == "2.0.0-server"
    # And the real repository: the package reads the server's own version file.
    from gcserver import __version__
    repo_server_version = Path(__file__).resolve().parents[2] / "VERSION"
    if not os.environ.get("GC_VERSION"):
        assert __version__ == repo_server_version.read_text().strip()


@pytest.mark.parametrize("env,expected", [("", "9.8.7-test"), ("1.2.3-env", "1.2.3-env")])
def test_version_lookup_in_image_layout(tmp_path, env, expected):
    """The image has /app/gcserver and /app/VERSION (no repo above): import must not fail (regression)."""
    import os
    import subprocess
    import sys
    pkg = tmp_path / "app" / "gcserver"
    pkg.mkdir(parents=True)
    src = Path(__file__).resolve().parents[1] / "gcserver" / "__init__.py"
    (pkg / "__init__.py").write_text(src.read_text())
    (tmp_path / "app" / "VERSION").write_text("9.8.7-test\n")
    run_env = {k: v for k, v in os.environ.items() if k not in ("GC_VERSION", "PYTHONPATH")}
    if env:
        run_env["GC_VERSION"] = env
    code = f"import sys; sys.path.insert(0, {str(tmp_path / 'app')!r}); import gcserver; print(gcserver.__version__)"
    out = subprocess.run([sys.executable, "-I", "-c", code],
                         cwd=tmp_path / "app", env=run_env, capture_output=True, text=True, timeout=30)
    assert out.returncode == 0, out.stderr
    assert out.stdout.strip() == expected
