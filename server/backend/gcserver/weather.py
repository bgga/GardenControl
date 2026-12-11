"""Optional weather provider (Open-Meteo). Disabled by default: no outbound request is made unless an admin
enables it with coordinates. The result is only a *suggestion* for the controllers' global adjustment
(adjust_pct); applying it creates configuration drafts the user reviews and applies explicitly."""
from __future__ import annotations

import time
from typing import Any

import httpx

from .db import Database

DEFAULTS = {"enabled": False, "latitude": None, "longitude": None, "reference_et0_mm": 4.0, "rain_skip_mm": 5.0,
            "frost_c": 2.0}
URL = "https://api.open-meteo.com/v1/forecast"
REFRESH_S = 3 * 3600


def config(db: Database) -> dict:
    c = dict(DEFAULTS)
    c.update(db.get_setting("weather", {}) or {})
    return c


def suggestion(forecast: dict, c: dict) -> dict:
    """Day 0 = today (Open-Meteo daily arrays with past_days=0)."""
    d = forecast.get("daily") or {}
    try:
        et0 = float(d["et0_fao_evapotranspiration"][0])
        rain = float(d["precipitation_sum"][0])
        tmin = float(d["temperature_2m_min"][0])
    except (KeyError, IndexError, TypeError, ValueError):
        return {"adjust_pct": None, "reason": "no_data"}
    if rain >= float(c["rain_skip_mm"]):
        return {"adjust_pct": 0, "reason": "rain_forecast", "rain_mm": rain, "et0_mm": et0}
    if tmin <= float(c["frost_c"]):
        return {"adjust_pct": 0, "reason": "frost_risk", "tmin_c": tmin, "et0_mm": et0}
    ref = float(c["reference_et0_mm"]) or 4.0
    pct = int(round(100.0 * max(et0 - rain, 0.0) / ref))
    return {"adjust_pct": max(0, min(200, pct)), "reason": "et0", "et0_mm": et0, "rain_mm": rain}


async def fetch(db: Database, transport: httpx.AsyncBaseTransport | None = None) -> dict:
    c = config(db)
    if not c["enabled"] or c["latitude"] is None or c["longitude"] is None:
        return {"enabled": False}
    params: dict[str, Any] = {
        "latitude": c["latitude"], "longitude": c["longitude"], "timezone": "auto", "forecast_days": 3,
        "daily": "precipitation_sum,et0_fao_evapotranspiration,temperature_2m_max,temperature_2m_min,wind_speed_10m_max",
    }
    async with httpx.AsyncClient(timeout=10, transport=transport) as cl:
        r = await cl.get(URL, params=params)
        r.raise_for_status()
        data = r.json()
    out = {"enabled": True, "fetched_at": int(time.time()), "daily": data.get("daily", {}),
           "units": data.get("daily_units", {}), "suggestion": suggestion(data, c), "source": "open-meteo.com"}
    db.set_setting("weather_cache", out)
    return out


def cached(db: Database) -> dict:
    c = config(db)
    if not c["enabled"]:
        return {"enabled": False, "config": c}
    return {**(db.get_setting("weather_cache", {}) or {}), "enabled": True, "config": c}
