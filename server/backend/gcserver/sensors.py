"""Readings of controller sensors (4-20 mA transmitters on RS485 modules): taken from GET status, kept per minute together
with the zone that was watering, and aggregated for charts (ADR-055, ADR-057). The controller keeps no readings of its own:
while the server or the link is down there is a gap, which is never filled in.

Firmware 0.6.0-rc.3/rc.4 sends only pressures, in `mbar`. Later firmware describes every sensor with `value`, `unit` and
`quality`; pressures are still stored in millibars, so their history goes on unchanged."""
from __future__ import annotations

import math
from typing import Any

from .db import Database, Reader

MAX_SENSORS = 16               # as in the firmware (kMaxSensors)
STATES = ("waiting", "ok", "off", "offline", "wrong_range", "open", "over", "stale", "saturated", "range_floor")
QUALITIES = ("good", "limit", "none")
ALARMS = ("low", "high")
MAX_AGE_MS = 15000             # an older reading says nothing about this minute
MBAR_MIN, MBAR_MAX = -2000, 110000
VALUE_MAX = 5_000_000          # beyond anything the firmware can send
KEEP_DAYS = 400                # a year and a month: the same season can be compared
STEPS = (60, 300, 900, 3600, 10800, 86400)
MAX_POINTS = 750
BANDS_MAX_S = 8 * 86400        # watering periods are marked on charts up to this long
PER_UNIT = {"pressure": 1000}  # stored values per presentation unit: millibars, everything else is stored as it is


def _int(v: Any, lo: int, hi: int) -> int | None:
    return v if isinstance(v, int) and not isinstance(v, bool) and lo <= v <= hi else None


def _num(v: Any, lo: float, hi: float) -> float | None:
    ok = isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and lo <= v <= hi
    return v if ok else None


def parse(status: dict) -> dict[int, dict]:
    """The `sensors` array of GET status, by sensor id. Unusable entries are dropped. `stored` is the value as kept in the
    database, `value` the same in the presentation unit; both are None without a measurement."""
    raw = status.get("sensors")
    out: dict[int, dict] = {}
    for s in raw[:MAX_SENSORS] if isinstance(raw, list) else []:
        sid = _int(s.get("id"), 1, 999) if isinstance(s, dict) else None
        # A state this server does not know yet is shown as it is, as long as the reading says what it is worth.
        if sid is None or (s.get("state") not in STATES and s.get("quality") not in QUALITIES):
            continue
        state, kind = str(s["state"])[:16], str(s.get("type", ""))[:16]
        quality = s.get("quality") if s.get("quality") in QUALITIES else "good" if state == "ok" else "none"
        if kind == "pressure":
            unit, decimals = "bar", _int(s.get("decimals"), 0, 4)
            stored: float | None = _int(s.get("mbar"), MBAR_MIN, MBAR_MAX) if state == "ok" else None
        else:
            unit, decimals = str(s.get("unit", ""))[:16], _int(s.get("decimals"), 0, 4)
            stored = _num(s.get("value"), -VALUE_MAX, VALUE_MAX) if quality != "none" else None
            if not kind or not unit:
                continue
        if stored is None and quality == "good":
            continue
        out[sid] = {"name": str(s.get("name", ""))[:64], "type": kind, "unit": unit, "decimals": 2 if decimals is None else decimals,
                    "state": state, "quality": quality, "stored": stored,
                    "value": None if stored is None else stored / PER_UNIT[kind] if kind in PER_UNIT else stored,
                    "alarm": s.get("alarm") if s.get("alarm") in ALARMS else None,
                    "current_ua": _int(s.get("current_ua"), 0, 65535), "age_ms": _int(s.get("age_ms"), 0, 2**53)}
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
        if r["stored"] is None or r["age_ms"] is None or r["age_ms"] > MAX_AGE_MS:
            continue
        key = (device_id, sid, r["type"], r["unit"])
        db.x("INSERT OR IGNORE INTO sensor_series(device_id,sensor_id,type,unit) VALUES(?,?,?,?)", key)
        db.x("""INSERT INTO sensor_minutes(series_id,ts,zone_id,n,sum,min,max,n_limit)
                SELECT id,?,?,1,?,?,?,? FROM sensor_series WHERE device_id=? AND sensor_id=? AND type=? AND unit=?
                ON CONFLICT(series_id,ts,zone_id) DO UPDATE SET n=n+1, sum=sum+excluded.sum, min=MIN(min,excluded.min),
                max=MAX(max,excluded.max), n_limit=n_limit+excluded.n_limit""",
             (minute, zone_id, r["stored"], r["stored"], r["stored"], 1 if r["quality"] == "limit" else 0, *key))


def prune(db: Database, ts: int) -> None:
    for s in db.q("SELECT id FROM sensor_series"):  # per series: the primary key begins with it, so nothing is scanned
        db.x("DELETE FROM sensor_minutes WHERE series_id=? AND ts<?", (s["id"], ts - KEEP_DAYS * 86400))
    db.x("DELETE FROM sensor_series WHERE NOT EXISTS (SELECT 1 FROM sensor_minutes m WHERE m.series_id=sensor_series.id)")


def forget(db: Database, device_id: str) -> None:
    db.x("DELETE FROM sensor_series WHERE device_id=?", (device_id,))  # with its minutes (ON DELETE CASCADE)


def history(db: Database | Reader, device_id: str, sensor_id: int, t_from: int, t_to: int, names: dict[int, str],
            current: tuple[str, str] | None = None, series_id: int = 0) -> dict:
    """Points for a chart (average, minimum and maximum per step), the same readings per watering zone, and the watering
    periods (to the minute) of the range. One answer holds one series: readings of another quantity or unit are never
    mixed in, `series` lists them. `current` (type, unit) is what the sensor measures now, `series_id` picks another one."""
    known = [dict(s) for s in db.q("""SELECT id, type, unit, (SELECT MIN(ts) FROM sensor_minutes WHERE series_id=s.id) AS first,
                                      (SELECT MAX(ts) FROM sensor_minutes WHERE series_id=s.id) AS last
                                      FROM sensor_series s WHERE device_id=? AND sensor_id=?""", (device_id, sensor_id))]
    known = sorted((s for s in known if s["last"] is not None), key=lambda s: s["last"], reverse=True)
    if series_id:
        chosen = next((s for s in known if s["id"] == series_id), None)
    elif current:
        chosen = next((s for s in known if (s["type"], s["unit"]) == current), None)
    else:
        chosen = known[0] if known else None
    kind, unit = (chosen["type"], chosen["unit"]) if chosen else current or ("", "")
    whole = kind in PER_UNIT

    def rounded(v: float) -> float:
        return round(v) if whole else round(v, 6)

    step = next((s for s in STEPS if (t_to - t_from) / s <= MAX_POINTS), STEPS[-1])
    args = (chosen["id"] if chosen else 0, t_from - t_from % 60, t_to)
    points = db.q("""SELECT ts-ts%? AS t, SUM(sum)/SUM(n) AS avg, MIN(min) AS min, MAX(max) AS max, SUM(n_limit) AS limited
                     FROM sensor_minutes WHERE series_id=? AND ts>=? AND ts<? GROUP BY t ORDER BY t""", (step, *args))
    zones = db.q("""SELECT zone_id, SUM(sum)/SUM(n) AS avg, MIN(min) AS min, MAX(max) AS max, COUNT(*) AS minutes
                    FROM sensor_minutes WHERE series_id=? AND ts>=? AND ts<? GROUP BY zone_id ORDER BY zone_id""", args)

    def named(zid: int) -> str:
        return names.get(zid) or f"#{zid}"

    bands: list[dict] = []
    if t_to - t_from <= BANDS_MAX_S:
        for m in db.q("SELECT ts, zone_id FROM sensor_minutes WHERE series_id=? AND ts>=? AND ts<? "
                      "AND zone_id>0 ORDER BY ts, zone_id", args):
            last = bands[-1] if bands else None
            if last and last["zone_id"] == m["zone_id"] and m["ts"] <= last["to"]:
                last["to"] = m["ts"] + 60
            else:  # two zones in one minute: the later one starts where the earlier one ends
                start = max(m["ts"], last["to"]) if last else m["ts"]
                bands.append({"zone_id": m["zone_id"], "name": named(m["zone_id"]), "from": start, "to": m["ts"] + 60})

    return {
        "step": step, "from": t_from, "to": t_to,
        "type": kind, "unit": unit, "per_unit": PER_UNIT.get(kind, 1),
        "points": [[p["t"], rounded(p["avg"]), rounded(p["min"]), rounded(p["max"])] for p in points],
        "limited": [p["t"] for p in points if p["limited"]],
        "zones": [{"zone_id": z["zone_id"], "name": named(z["zone_id"]) if z["zone_id"] else "", "avg": rounded(z["avg"]),
                   "min": rounded(z["min"]), "max": rounded(z["max"]), "minutes": z["minutes"]} for z in zones],
        "watering": [b for b in bands if b["to"] > b["from"]],
        "series_id": chosen["id"] if chosen else None,
        "series": [{"id": s["id"], "type": s["type"], "unit": s["unit"], "from": s["first"], "to": s["last"] + 60} for s in known],
    }


# ---- configuration -------------------------------------------------------------------------------------------------
def config_unit(s: dict) -> str:
    """Unit of a sensor of the configuration; a pressure does not carry one."""
    return "bar" if s.get("type") == "pressure" else str(s.get("unit", ""))[:16]


def config_errors(config: dict, max_sensors: int = MAX_SENSORS) -> list[dict]:
    """Mistakes in `sensors` that can be told without the controller, in its notation ({path, code}). A draft may wait for
    an unreachable controller, so they are better found when it is saved. The controller checks everything again."""
    lst = config.get("sensors")
    if lst is None:
        return []
    if not isinstance(lst, list):
        return [{"path": "sensors", "code": "type"}]
    out: list[dict] = []
    if len(lst) > max_sensors:
        out.append({"path": "sensors", "code": "too_many"})

    def ids(section: Any, key: str) -> set:
        return {_int(x.get(key), 1, 999) for x in section if isinstance(x, dict)} if isinstance(section, list) else set()

    rs485 = config.get("rs485")
    modules, zones = ids(rs485.get("modules") if isinstance(rs485, dict) else None, "address"), ids(config.get("zones"), "id")
    used_ids: set[int] = set()
    used_inputs: set[tuple] = set()
    for i, s in enumerate(lst):
        def bad(key: str, code: str, i: int = i) -> None:
            out.append({"path": f"sensors[{i}]" + (f".{key}" if key else ""), "code": code})

        if not isinstance(s, dict):
            bad("", "type")
            continue
        sid = _int(s.get("id"), 1, 999)
        where = module, channel = _int(s.get("module"), 1, 247), _int(s.get("channel"), 1, 8)
        if sid is None or sid in used_ids:
            bad("id", "range" if sid is None else "duplicate")
        used_ids.add(sid or 0)
        name = s.get("name")
        if not isinstance(name, str) or not 1 <= len(name.encode()) <= 32:
            bad("name", "length")
        if module is None or module not in modules:
            bad("module", "unknown_ref")
        if channel is None:
            bad("channel", "range")
        elif where in used_inputs:
            bad("channel", "duplicate")
        used_inputs.add(where)
        keys = ("min_mbar", "max_mbar") if s.get("type") == "pressure" else ("value_4ma", "value_20ma")
        scale = [_num(s.get(k, 0 if k == "min_mbar" else None), -1_000_000, 1_000_000) for k in keys]
        for k, v in zip(keys, scale, strict=True):
            if v is None:
                bad(k, "required" if s.get(k) is None else "range")
        if scale[0] is not None and scale[1] is not None:
            if s.get("type") == "pressure":
                if scale[1] - scale[0] < 100:
                    bad(keys[1], "range")
            elif scale[0] == scale[1]:
                bad(keys[1], "equal_ends")
            elif scale[1] < scale[0] and s.get("type") != "generic_linear":
                bad(keys[1], "descending")
        if s.get("type") == "generic_linear" and (not isinstance(s.get("unit"), str) or not 1 <= len(s["unit"].encode()) <= 16):
            bad("unit", "length" if s.get("unit") else "required")
        low, high = (_num(s.get(k), -1_000_000, 1_000_000) for k in ("alarm_low", "alarm_high"))
        if low is not None and high is not None and low >= high:
            bad("alarm_high", "below_low")
        raw = s.get("zones", [])
        assigned = [_int(z, 1, 999) for z in raw] if isinstance(raw, list) else [None]
        if any(z is None or z not in zones for z in assigned):
            bad("zones", "unknown_ref" if isinstance(raw, list) else "type")
        elif len(set(assigned)) != len(assigned):
            bad("zones", "duplicate")
    return out
