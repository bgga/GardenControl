"""Notification delivery: in-app (always) and an optional generic webhook (admin-configured URL, JSON POST;
works with ntfy, Gotify or a Home Assistant webhook). Disabled unless configured."""
from __future__ import annotations

import logging
from urllib.parse import urlsplit

import httpx

from .db import Database

log = logging.getLogger("gcserver.notify")
LEVELS = {"info": 0, "warning": 1, "critical": 2}


def valid_webhook(url: str) -> bool:
    if not url:
        return True
    try:
        u = urlsplit(url)
        _ = u.port  # raises for a port out of range
    except ValueError:
        return False
    return u.scheme in ("http", "https") and bool(u.hostname) and not u.username and not u.password


class Notifier:
    def __init__(self, db: Database, transport: httpx.AsyncBaseTransport | None = None):
        self.db = db
        self.transport = transport

    async def deliver(self, n: dict) -> None:
        cfg = self.db.get_setting("notifications", {}) or {}
        url = cfg.get("webhook_url", "")
        if not url or LEVELS.get(n["level"], 0) < LEVELS.get(cfg.get("min_level", "warning"), 1):
            return
        body = {"source": "gardencontrol-server", **{k: n[k] for k in ("level", "code", "device_id", "detail", "created_at")}}
        try:
            async with httpx.AsyncClient(timeout=5, transport=self.transport, follow_redirects=False) as c:
                r = await c.post(url, json=body)
            res = f"webhook:{r.status_code}"
        except httpx.HTTPError as e:
            res = f"webhook_error:{type(e).__name__}"
            log.warning("webhook delivery failed: %s", res)
        self.db.x("UPDATE notifications SET delivery=? WHERE id=?", (res, n["id"]))
