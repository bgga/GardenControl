"""Watering statistics, water use and cost (server-side zone flow rates), and the irrigation calendar.
Nothing is estimated without data: zones without a configured flow rate report liters/cost as null."""
from __future__ import annotations

import json
from datetime import date, datetime, timedelta, timezone
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from .db import Database, Reader


def tz_or_utc(name: str | None) -> ZoneInfo | timezone:
    try:
        return ZoneInfo(name) if name else timezone.utc
    except (ZoneInfoNotFoundError, ValueError):
        return timezone.utc


def _bucket(ts: int, group: str, tz) -> str | None:
    try:
        d = datetime.fromtimestamp(ts, tz)
    except (OverflowError, OSError, ValueError):  # rows stored before ingestion clamped timestamps
        return None
    if group == "month":
        return d.strftime("%Y-%m")
    if group == "week":
        y, w, _ = d.isocalendar()
        return f"{y}-W{w:02d}"
    return d.strftime("%Y-%m-%d")


def stats(db: Database | Reader, t_from: int, t_to: int, group: str, device_id: str | None, tz_name: str) -> dict:
    tz = tz_or_utc(tz_name)
    price = db.get_setting("water_price_per_m3", None)
    currency = db.get_setting("currency", "PLN")
    args: list = [t_from, t_to]
    where = "r.ended_utc IS NOT NULL AND r.ended_utc >= ? AND r.ended_utc < ?"
    if device_id:
        where += " AND r.device_id = ?"
        args.append(device_id)
    # `where` holds constant fragments only; values are bound parameters.
    rows = db.q(f"""SELECT r.device_id, r.zone_id, r.actual_s, r.ended_utc, r.reason, r.origin, m.flow_lpm
                    FROM runs r LEFT JOIN zone_meta m ON m.device_id=r.device_id AND m.zone_id=r.zone_id
                    WHERE {where}""", args)  # noqa: S608
    names = _zone_names(db)
    series: dict[str, dict] = {}
    zones: dict[tuple[str, int], dict] = {}
    totals = {"runs": 0, "seconds": 0, "liters": 0.0, "cost": 0.0, "liters_complete": True}
    for r in rows:
        bucket = _bucket(r["ended_utc"], group, tz)
        if bucket is None:
            continue
        liters = (r["actual_s"] / 60.0) * r["flow_lpm"] if r["flow_lpm"] else None
        cost = liters / 1000.0 * price if (liters is not None and price is not None) else None
        b = series.setdefault(bucket, {"runs": 0, "seconds": 0, "liters": 0.0, "cost": 0.0})
        z = zones.setdefault((r["device_id"], r["zone_id"]), {
            "device_id": r["device_id"], "zone_id": r["zone_id"],
            "name": names.get((r["device_id"], r["zone_id"]), f"#{r['zone_id']}"), "flow_lpm": r["flow_lpm"],
            "runs": 0, "seconds": 0, "liters": 0.0 if r["flow_lpm"] else None, "cost": 0.0 if liters is not None and price is not None else None,
            "stopped_early": 0})
        for agg in (b, z, totals):
            agg["runs"] += 1
            agg["seconds"] += r["actual_s"]
        if r["reason"] != "completed":
            z["stopped_early"] += 1
        if liters is not None:
            b["liters"] += liters
            totals["liters"] += liters
            z["liters"] = (z["liters"] or 0.0) + liters
            if cost is not None:
                b["cost"] += cost
                totals["cost"] += cost
                z["cost"] = (z["cost"] or 0.0) + cost
        else:
            totals["liters_complete"] = False
    missing = sorted({f"{k[0]}:{k[1]}" for k, v in zones.items() if v["flow_lpm"] is None})
    return {
        "group": group, "from": t_from, "to": t_to, "timezone": str(tz), "currency": currency,
        "price_per_m3": price, "series": [{"bucket": k, **_round(v)} for k, v in sorted(series.items())],
        "zones": [_round(v) for v in sorted(zones.values(), key=lambda v: (v["device_id"], v["zone_id"]))],
        "totals": _round(totals), "missing_flow": missing,
    }


def _round(d: dict) -> dict:
    return {k: (round(v, 2) if isinstance(v, float) else v) for k, v in d.items()}


def _zone_names(db: Database | Reader) -> dict[tuple[str, int], str]:
    out = {}
    for r in db.q("SELECT device_id, reported_config FROM devices WHERE reported_config IS NOT NULL"):
        try:
            for z in json.loads(r["reported_config"]).get("zones", []):
                out[(r["device_id"], int(z["id"]))] = str(z.get("name", ""))
        except (ValueError, KeyError, TypeError):
            continue
    return out


def runs_on(prog: dict, d: date) -> bool:
    """Mirror of Scheduler::runs_on() in the controller core (ADR-047). Older firmware reports only weekdays."""
    lo, hi, md = str(prog.get("season_from") or ""), str(prog.get("season_to") or ""), d.strftime("%m-%d")
    if lo and hi and not (lo <= md <= hi if lo <= hi else md >= lo or md <= hi):
        return False
    rule = prog.get("day_rule", "weekdays")
    if rule == "interval":
        try:
            days = (d - date.fromisoformat(str(prog.get("interval_start")))).days
            return days >= 0 and days % int(prog.get("interval_days", 0)) == 0
        except (ValueError, TypeError, ZeroDivisionError):
            return False
    if rule in ("odd", "even"):
        return d.day % 2 == (1 if rule == "odd" else 0)
    return d.isoweekday() in {int(x) for x in prog.get("weekdays", [])}


def step_seconds(cfg: dict, zone: dict, duration_s: int, month: int) -> int:
    """Mirror of adjusted_step_seconds() in the controller core: global x month x zone, clamped to max_s (ADR-048)."""
    monthly = cfg.get("adjust_monthly") or {}
    adj = max(int(cfg.get("adjust_pct", 100)), 0) * (int(monthly["pct"][month - 1]) if monthly.get("enabled") else 100)
    return min((duration_s * adj * int(zone.get("adjust_pct", 100)) + 500_000) // 1_000_000, int(zone.get("max_s", 0) or 0))


def program_seconds(cfg: dict, prog: dict, month: int) -> int:
    """Planned length of a run that starts in `month`: steps adjusted as in adjusted_step_seconds() of the controller
    core (global x month x zone, clamped; ADR-048), a gap before every further cycle, master valve. Soak waits are
    not included."""
    zones = {int(z["id"]): z for z in cfg.get("zones", []) if isinstance(z, dict) and "id" in z}
    gap = int((cfg.get("limits") or {}).get("gap_s", 0))
    total, n = 0, 0
    for st in prog.get("steps", []):
        z = zones.get(int(st.get("zone_id", 0)))
        if not z or not z.get("enabled", True):
            continue
        sec = step_seconds(cfg, z, int(st.get("duration_s", 0)), month)
        if sec <= 0:
            continue
        total += sec
        cycle = int(z.get("cycle_s", 0) or 0)
        n += -(-sec // cycle) if cycle else 1
    if n > 1:
        total += gap * (n - 1)
    m = cfg.get("master") or {}
    if m.get("enabled") and n:
        total += int(m.get("lead_s", 0)) + int(m.get("lag_s", 0))
    return total


def zone_history(db: Database, device_id: str, tz, now_ts: int) -> dict[int, dict]:
    """Per zone: end of the last watering, seconds watered on that day (local to the controller) and in the last
    7 days. A day, not a single run: Cycle & Soak splits one watering into several runs."""
    out: dict[int, dict] = {}
    for r in db.q("""SELECT zone_id, MAX(ended_utc) AS last FROM runs WHERE device_id=? AND actual_s>0
                     AND ended_utc IS NOT NULL GROUP BY zone_id""", (device_id,)):
        try:
            day = datetime.fromtimestamp(r["last"], tz).replace(hour=0, minute=0, second=0, microsecond=0)
        except (OverflowError, OSError, ValueError):  # rows stored before ingestion clamped timestamps
            continue
        day_start = int(day.timestamp())
        s = db.one("""SELECT SUM(CASE WHEN ended_utc>=? THEN actual_s ELSE 0 END) AS day_s,
                             SUM(CASE WHEN ended_utc>=? THEN actual_s ELSE 0 END) AS week_s
                      FROM runs WHERE device_id=? AND zone_id=? AND ended_utc>=?""",
                   (day_start, now_ts - 7 * 86400, device_id, r["zone_id"], min(day_start, now_ts - 7 * 86400)))
        out[int(r["zone_id"])] = {"last_utc": r["last"], "last_day_s": s["day_s"] or 0, "week_s": s["week_s"] or 0}
    return out


def zone_next(cfg: dict, next_runs: dict[int, str | None]) -> dict[int, dict]:
    """Per zone: the nearest scheduled start of an enabled program that waters it. `next_runs` are the starts reported
    by the controller (program id -> ISO time); the server does not work them out on its own. A zone that is in an
    enabled program whose start is unknown has `utc` null; a zone in no enabled program is missing."""
    tz = tz_or_utc((cfg.get("time") or {}).get("tz_name"))
    zones = {int(z["id"]): z for z in cfg.get("zones", []) if isinstance(z, dict) and "id" in z}
    out: dict[int, dict] = {}
    for prog in cfg.get("programs", []):
        if not prog.get("enabled"):
            continue
        utc = None
        try:
            utc = int(datetime.fromisoformat(str(next_runs.get(int(prog["id"])))).timestamp())
        except ValueError:
            pass
        month = (datetime.fromtimestamp(utc, tz) if utc else datetime.now(tz)).month
        for st in prog.get("steps", []):
            z = zones.get(int(st.get("zone_id", 0)))
            if not z or not z.get("enabled", True):
                continue
            sec = step_seconds(cfg, z, int(st.get("duration_s", 0)), month)
            cur = out.get(int(z["id"]))
            if sec <= 0 or (cur and cur["utc"] and (utc is None or cur["utc"] <= utc)):
                continue
            out[int(z["id"])] = {"utc": utc, "program": str(prog.get("name", "")), "seconds": sec}
    return out


def calendar(db: Database, t_from: int, t_to: int, device_id: str | None) -> dict:
    """Planned program occurrences (from the controllers' reported configuration) and past runs."""
    t_to = min(t_to, t_from + 62 * 86400)
    planned = []
    q = "SELECT device_id, name, reported_config FROM devices WHERE adopted=1 AND reported_config IS NOT NULL"
    args: list = []
    if device_id:
        q += " AND device_id=?"
        args.append(device_id)
    for row in db.q(q, args):
        try:
            cfg = json.loads(row["reported_config"])
        except ValueError:
            continue
        tz = tz_or_utc((cfg.get("time") or {}).get("tz_name"))
        start_day = datetime.fromtimestamp(t_from, tz).date()
        end_day = datetime.fromtimestamp(t_to, tz).date()
        for prog in cfg.get("programs", []):
            if not prog.get("enabled"):
                continue
            d: date = start_day
            while d <= end_day:
                if runs_on(prog, d):
                    dur = program_seconds(cfg, prog, d.month)
                    for hm in prog.get("start_times", []):
                        try:
                            hh, mm = (int(x) for x in str(hm).split(":"))
                        except ValueError:
                            continue
                        local = datetime(d.year, d.month, d.day, hh, mm, tzinfo=tz)
                        utc = local.astimezone(timezone.utc)
                        exists = utc.astimezone(tz).replace(tzinfo=None) == local.replace(tzinfo=None)
                        ts = int(utc.timestamp())
                        if t_from <= ts < t_to:
                            planned.append({"device_id": row["device_id"], "device_name": row["name"],
                                            "program_id": prog.get("id"), "program": prog.get("name", ""),
                                            "start_utc": ts, "local": local.isoformat(), "duration_s": dur,
                                            "skipped_dst": not exists})
                d += timedelta(days=1)
    rargs: list = [t_from, t_to]
    rq = "SELECT * FROM runs WHERE ended_utc >= ? AND ended_utc < ?"
    if device_id:
        rq += " AND device_id=?"
        rargs.append(device_id)
    runs = [dict(r) for r in db.q(rq + " ORDER BY ended_utc", rargs)]
    planned.sort(key=lambda p: p["start_utc"])
    return {"from": t_from, "to": t_to, "planned": planned, "runs": runs,
            "note": "planned starts happen only in auto mode, with valid time and no rain/STOP input"}
