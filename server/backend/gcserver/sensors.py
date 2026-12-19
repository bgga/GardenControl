"""Readings of controller sensors (pressure on RS485 modules, firmware from 0.6.0-rc.3): taken from GET status, kept
per minute together with the zone that was watering, and aggregated for charts (ADR-055). The controller keeps no
readings of its own: while the server or the link is down there is a gap, which is never filled in."""
from __future__ import annotations

from typing import Any

from .db import Database

MAX_SENSORS = 8                # as in the firmware (kMaxSensors)
STATES = ("waiting", "ok", "off", "offline", "wrong_range", "open", "over")
MAX_AGE_MS = 15000             # an older reading says nothing about this minute
MBAR_MIN, MBAR_MAX = -2000, 110000
KEEP_DAYS = 400                # a year and a month: the same season can be compared
STEPS = (60, 300, 900, 3600, 10800, 86400)
MAX_POINTS = 750
BANDS_MAX_S = 8 * 86400        # watering periods are marked on charts up to this long


def _int(v: Any, lo: int, hi: int) -> int | None:
    return v if isinstance(v, int) and not isinstance(v, bool) and lo <= v <= hi else None


def parse(status: dict) -> dict[int, dict]:
    """The `sensors` array of GET status, by sensor id. Unusable entries are dropped."""
    raw = status.get("sensors")
    out: dict[int, dict] = {}
    for s in raw[:MAX_SENSORS] if isinstance(raw, list) else []:
        sid = _int(s.get("id"), 1, 999) if isinstance(s, dict) else None
        if sid is None or s.get("state") not in STATES:
            continue
        mbar = _int(s.get("mbar"), MBAR_MIN, MBAR_MAX) if s["state"] == "ok" else None
        if s["state"] == "ok" and mbar is None:
            continue
        out[sid] = {"name": str(s.get("name", ""))[:64], "type": str(s.get("type", ""))[:16], "state": s["state"],
                    "mbar": mbar, "current_ua": _int(s.get("current_ua"), 0, 65535),
                    "age_ms": _int(s.get("age_ms"), 0, 2**53)}
    return out


def watering_zone(status: dict) -> int:
    """Zone that waters in this very status document, 0 = every zone valve is closed."""
    cur = status.get("current")
    if status.get("phase") != "watering" or not isinstance(cur, dict):
        return 0
    return _int(cur.get("zone_id"), 1, 999) or 0


def store(db: Database, device_id: str, readings: dict[int, dict], zone_id: int, ts: int) -> None:
    minute = ts - ts % 60
    for sid, r in readings.items():
        if r["mbar"] is None or r["age_ms"] is None or r["age_ms"] > MAX_AGE_MS:
            continue
        db.x("""INSERT INTO sensor_minutes(device_id,sensor_id,ts,zone_id,n,sum_mbar,min_mbar,max_mbar)
                VALUES(?,?,?,?,1,?,?,?)
                ON CONFLICT(device_id,sensor_id,ts,zone_id) DO UPDATE SET n=n+1, sum_mbar=sum_mbar+excluded.sum_mbar,
                min_mbar=MIN(min_mbar,excluded.min_mbar), max_mbar=MAX(max_mbar,excluded.max_mbar)""",
             (device_id, sid, minute, zone_id, r["mbar"], r["mbar"], r["mbar"]))


def prune(db: Database, ts: int) -> None:
    db.x("DELETE FROM sensor_minutes WHERE ts<?", (ts - KEEP_DAYS * 86400,))


def history(db: Database, device_id: str, sensor_id: int, t_from: int, t_to: int, names: dict[int, str]) -> dict:
    """Points for a chart (average, minimum and maximum per step), the same readings per watering zone, and the
    watering periods (to the minute) of the range."""
    step = next((s for s in STEPS if (t_to - t_from) / s <= MAX_POINTS), STEPS[-1])
    args = (device_id, sensor_id, t_from - t_from % 60, t_to)
    points = db.q("""SELECT ts-ts%? AS t, ROUND(1.0*SUM(sum_mbar)/SUM(n)) AS avg, MIN(min_mbar) AS min, MAX(max_mbar) AS max
                     FROM sensor_minutes WHERE device_id=? AND sensor_id=? AND ts>=? AND ts<? GROUP BY t ORDER BY t""",
                  (step, *args))
    zones = db.q("""SELECT zone_id, ROUND(1.0*SUM(sum_mbar)/SUM(n)) AS avg, MIN(min_mbar) AS min, MAX(max_mbar) AS max,
                    COUNT(*) AS minutes FROM sensor_minutes WHERE device_id=? AND sensor_id=? AND ts>=? AND ts<?
                    GROUP BY zone_id ORDER BY zone_id""", args)

    def named(zid: int) -> str:
        return names.get(zid) or f"#{zid}"

    bands: list[dict] = []
    if t_to - t_from <= BANDS_MAX_S:
        for m in db.q("SELECT ts, zone_id FROM sensor_minutes WHERE device_id=? AND sensor_id=? AND ts>=? AND ts<? "
                      "AND zone_id>0 ORDER BY ts, zone_id", args):
            last = bands[-1] if bands else None
            if last and last["zone_id"] == m["zone_id"] and m["ts"] <= last["to"]:
                last["to"] = m["ts"] + 60
            else:  # two zones in one minute: the later one starts where the earlier one ends
                start = max(m["ts"], last["to"]) if last else m["ts"]
                bands.append({"zone_id": m["zone_id"], "name": named(m["zone_id"]), "from": start, "to": m["ts"] + 60})

    return {
        "step": step, "from": t_from, "to": t_to,
        "points": [[p["t"], int(p["avg"]), p["min"], p["max"]] for p in points],
        "zones": [{"zone_id": z["zone_id"], "name": named(z["zone_id"]) if z["zone_id"] else "", "avg": int(z["avg"]),
                   "min": z["min"], "max": z["max"], "minutes": z["minutes"]} for z in zones],
        "watering": [b for b in bands if b["to"] > b["from"]],
    }
