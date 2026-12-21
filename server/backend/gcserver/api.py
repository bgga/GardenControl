"""HTTP API of GardenControl Server (/api/...) and the WebSocket feed (/api/ws)."""
from __future__ import annotations

import asyncio
import hmac
import json
import math
import os
import tempfile
import time
from pathlib import Path
from typing import Any
from urllib.parse import urlsplit
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from fastapi import APIRouter, Depends, Request, WebSocket, WebSocketDisconnect
from fastapi.exceptions import RequestValidationError
from fastapi.responses import FileResponse, JSONResponse, Response
from pydantic import BaseModel, Field

from . import __version__, backup, firmware, sensors, stats, weather
from . import protocol as P
from .db import now
from .notify import valid_webhook
from .rest_client import validate_rest_url
from .security import dummy_password_check, hash_password, new_token, password_ok, token_hash, verify_password

SESSION_COOKIE = "gc_session"
ROLE_RANK = {"viewer": 0, "operator": 1, "admin": 2}
UPLOAD_MAX = 4 * 1024 * 1024
RESTORE_MAX = 256 * 1024 * 1024


class ApiError(Exception):
    # Positional-only: details may carry their own "status" or "code" (e.g. the HTTP status of a controller or of
    # GitHub) without clashing with the parameters (that raised TypeError, i.e. HTTP 500, before).
    def __init__(self, status: int, code: str, /, **extra: Any):
        self.status, self.code, self.extra = status, code, extra


async def api_error_handler(_request: Request, exc: ApiError) -> JSONResponse:
    return JSONResponse({"error": exc.code, **exc.extra}, status_code=exc.status)


async def invalid_request_handler(_request: Request, exc: Exception) -> JSONResponse:
    """Input that does not fit the model or the database. The rejected value is not repeated in the answer: it may be a
    password, or a number JSON cannot express."""
    detail = [{"loc": [str(x) for x in e["loc"]], "type": e["type"]} for e in exc.errors()] \
        if isinstance(exc, RequestValidationError) else [{"loc": [], "type": type(exc).__name__}]
    return JSONResponse({"error": "invalid_request", "detail": detail}, status_code=422)


def ctx(request: Request):
    return request.app.state.ctx


# ---- authentication ------------------------------------------------------------------------------------------
def _session_user(c, token: str | None, touch: bool = True) -> dict | None:
    if not token:
        return None
    th = token_hash(token)
    r = c.db.one("""SELECT s.token_hash, s.csrf, s.created_at, s.last_seen, u.id, u.username, u.role, u.language,
                    u.disabled FROM sessions s JOIN users u ON u.id = s.user_id WHERE s.token_hash=?""", (th,))
    if r is None or r["disabled"]:
        return None
    t = now()
    if t - r["last_seen"] > c.settings.session_idle_s or t - r["created_at"] > c.settings.session_absolute_s:
        c.db.x("DELETE FROM sessions WHERE token_hash=?", (th,))
        return None
    if touch and t - r["last_seen"] > 60:
        c.db.x("UPDATE sessions SET last_seen=? WHERE token_hash=?", (t, th))
    return {"id": r["id"], "username": r["username"], "role": r["role"], "language": r["language"],
            "csrf": r["csrf"], "token_hash": th}


def require(role: str):
    def dep(request: Request) -> dict:
        c = ctx(request)
        u = _session_user(c, request.cookies.get(SESSION_COOKIE))
        if u is None:
            raise ApiError(401, "unauthorized")
        if request.method not in ("GET", "HEAD", "OPTIONS"):
            # As bytes: compare_digest() refuses text with characters outside ASCII.
            if not hmac.compare_digest(request.headers.get("x-csrf-token", "").encode("utf-8", "replace"), u["csrf"].encode()):
                raise ApiError(403, "csrf")
        if ROLE_RANK[u["role"]] < ROLE_RANK[role]:
            raise ApiError(403, "forbidden", required=role)
        return u
    return dep


viewer, operator, admin = require("viewer"), require("operator"), require("admin")


def _new_session(c, user_id: int, response: Response) -> str:
    tok, csrf = new_token(), new_token()
    c.db.x("INSERT INTO sessions(token_hash,user_id,csrf,created_at,last_seen) VALUES(?,?,?,?,?)",
           (token_hash(tok), user_id, csrf, now(), now()))
    # Bound the number of sessions per user.
    c.db.x("""DELETE FROM sessions WHERE user_id=? AND token_hash NOT IN
              (SELECT token_hash FROM sessions WHERE user_id=? ORDER BY last_seen DESC LIMIT 10)""", (user_id, user_id))
    response.set_cookie(SESSION_COOKIE, tok, httponly=True, samesite="strict", secure=c.settings.secure_cookies,
                        path="/", max_age=c.settings.session_absolute_s)
    return csrf


def _user_out(u) -> dict:
    return {"id": u["id"], "username": u["username"], "role": u["role"], "language": u["language"]}


# ---- request models -----------------------------------------------------------------------------------------
class SetupIn(BaseModel):
    code: str = Field(max_length=16)
    username: str = Field(min_length=1, max_length=32, pattern=r"^[A-Za-z0-9_.-]+$")
    password: str = Field(max_length=256)


class LoginIn(BaseModel):
    username: str = Field(max_length=64)
    password: str = Field(max_length=256)


class PasswordIn(BaseModel):
    current: str = Field(max_length=256)
    new: str = Field(max_length=256)


class MeIn(BaseModel):
    language: str = Field(pattern=r"^(pl|en)$")


class UserIn(BaseModel):
    username: str = Field(min_length=1, max_length=32, pattern=r"^[A-Za-z0-9_.-]+$")
    password: str = Field(max_length=256)
    role: str = Field(pattern=r"^(admin|operator|viewer)$")
    language: str = Field(default="pl", pattern=r"^(pl|en)$")


class UserPatch(BaseModel):
    role: str | None = Field(default=None, pattern=r"^(admin|operator|viewer)$")
    disabled: bool | None = None
    password: str | None = Field(default=None, max_length=256)


class AdoptIn(BaseModel):
    name: str = Field(default="", max_length=48)
    rest_url: str = Field(default="", max_length=200)
    api_token: str = Field(default="", max_length=80, pattern=r"^(gct_[0-9a-f]{64})?$")


class DevicePatch(BaseModel):
    name: str | None = Field(default=None, min_length=1, max_length=48)


class CommandIn(BaseModel):
    command: str = Field(max_length=24)
    object_id: int = Field(default=0, ge=0, le=999)
    duration_s: int = Field(default=0, ge=0, le=86400)
    mode: str = Field(default="", max_length=16)


class DraftIn(BaseModel):
    base_revision: int = Field(ge=0)
    config: dict
    base_config: dict | None = None  # what the edit started from: lets an outdated edit be kept as a conflict


class ZoneMetaIn(BaseModel):
    flow_lpm: float | None = Field(default=None, ge=0, le=1000)
    area_m2: float | None = Field(default=None, ge=0, le=100000)
    color: str | None = Field(default=None, pattern=r"^#[0-9a-fA-F]{6}$")
    map_points: list[list[float]] | None = Field(default=None, max_length=64)


class SettingsIn(BaseModel):
    water_price_per_m3: float | None = Field(default=None, ge=0, le=1000)
    currency: str = Field(default="PLN", pattern=r"^[A-Z]{3}$")
    timezone: str = Field(default="Europe/Warsaw", max_length=64)
    retention_days: int = Field(default=0, ge=0, le=36500)
    notifications: dict = Field(default_factory=dict)
    weather: dict = Field(default_factory=dict)


class WeatherDraftsIn(BaseModel):
    device_ids: list[str] = Field(max_length=64)
    adjust_pct: int = Field(ge=0, le=200)


class ReadIn(BaseModel):
    ids: list[int] = Field(default_factory=list, max_length=500)
    all: bool = False


router = APIRouter(prefix="/api")


# ---- public --------------------------------------------------------------------------------------------------
@router.get("/health")
async def health(request: Request):
    c = ctx(request)
    body = {"status": "ok", "version": __version__, "mqtt_connected": bool(c.mqtt and c.mqtt.connected)}
    if not c.manager.background_ok():  # polling or supervision is failing (e.g. disk full): see the log
        return JSONResponse({**body, "status": "background_failed"}, status_code=503)
    return body


@router.get("/setup")
async def setup_status(request: Request):
    c = ctx(request)
    needed = c.db.one("SELECT COUNT(*) AS n FROM users")["n"] == 0
    return {"needed": needed, "active": bool(needed and c.setup and c.setup.active())}


@router.post("/setup")
async def setup(body: SetupIn, request: Request, response: Response):
    c = ctx(request)
    if c.db.one("SELECT COUNT(*) AS n FROM users")["n"] != 0:
        raise ApiError(403, "setup_closed")
    if c.setup is None or not c.setup.active():
        raise ApiError(403, "setup_closed", message="restart the server to get a new setup code")
    if not c.setup.check(body.code):
        raise ApiError(401, "unauthorized")
    if not password_ok(body.password):
        raise ApiError(422, "weak_password")
    pw_hash = await asyncio.to_thread(hash_password, body.password)
    if c.db.one("SELECT COUNT(*) AS n FROM users")["n"] != 0:
        raise ApiError(403, "setup_closed")
    cur = c.db.x("INSERT INTO users(username,pw_hash,role,created_at) VALUES(?,?, 'admin', ?)",
                 (body.username, pw_hash, now()))
    c.setup = None
    user = {"id": cur.lastrowid, "username": body.username}
    c.db.audit("setup_admin_created", user)
    csrf = _new_session(c, cur.lastrowid, response)
    return {"user": {"id": cur.lastrowid, "username": body.username, "role": "admin", "language": "pl"}, "csrf": csrf}


@router.post("/auth/login")
async def login(body: LoginIn, request: Request, response: Response):
    c = ctx(request)
    ip = request.client.host if request.client else "?"
    keys = ("ip:" + ip, "user:" + body.username.lower())
    wait = c.throttle.retry_after(*keys)
    if wait:
        raise ApiError(429, "rate_limited", retry_after=wait)
    u = c.db.one("SELECT * FROM users WHERE username=?", (body.username,))
    if u is None:
        await asyncio.to_thread(dummy_password_check, body.password)
        ok = False
    else:
        ok = await asyncio.to_thread(verify_password, body.password, u["pw_hash"])
    if u is None or u["disabled"] or not ok:
        # Per-user backoff only for names that exist: junk names cannot grow (and so reset) the table.
        c.throttle.failed(*(keys if u is not None else keys[:1]))
        c.db.audit("login_failed", None, "", body.username[:32])
        raise ApiError(401, "unauthorized")
    c.throttle.ok(*keys)
    csrf = _new_session(c, u["id"], response)
    c.db.audit("login", {"id": u["id"], "username": u["username"]})
    return {"user": _user_out(u), "csrf": csrf}


@router.post("/auth/logout")
async def logout(request: Request, response: Response, u: dict = Depends(viewer)):
    ctx(request).db.x("DELETE FROM sessions WHERE token_hash=?", (u["token_hash"],))
    response.delete_cookie(SESSION_COOKIE, path="/")
    return {"ok": True}


@router.get("/auth/me")
async def me(u: dict = Depends(viewer)):
    return {"user": {k: u[k] for k in ("id", "username", "role", "language")}, "csrf": u["csrf"]}


@router.patch("/auth/me")
async def me_patch(body: MeIn, request: Request, u: dict = Depends(viewer)):
    ctx(request).db.x("UPDATE users SET language=? WHERE id=?", (body.language, u["id"]))
    return {"ok": True}


@router.post("/auth/password")
async def change_password(body: PasswordIn, request: Request, response: Response, u: dict = Depends(viewer)):
    c = ctx(request)
    row = c.db.one("SELECT pw_hash FROM users WHERE id=?", (u["id"],))
    if not await asyncio.to_thread(verify_password, body.current, row["pw_hash"]):
        raise ApiError(401, "unauthorized")
    if not password_ok(body.new):
        raise ApiError(422, "weak_password")
    c.db.x("UPDATE users SET pw_hash=? WHERE id=?", (await asyncio.to_thread(hash_password, body.new), u["id"]))
    c.db.x("DELETE FROM sessions WHERE user_id=?", (u["id"],))
    c.db.audit("password_changed", u)
    return {"ok": True, "csrf": _new_session(c, u["id"], response)}


# ---- users ---------------------------------------------------------------------------------------------------
@router.get("/users")
async def users(request: Request, _u: dict = Depends(admin)):
    rows = ctx(request).db.q("SELECT id, username, role, language, disabled, created_at FROM users ORDER BY username")
    return {"users": [dict(r) for r in rows]}


@router.post("/users")
async def user_create(body: UserIn, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    if not password_ok(body.password):
        raise ApiError(422, "weak_password")
    if c.db.one("SELECT 1 FROM users WHERE username=?", (body.username,)):
        raise ApiError(409, "exists")
    pw_hash = await asyncio.to_thread(hash_password, body.password)
    cur = c.db.x("INSERT INTO users(username,pw_hash,role,language,created_at) VALUES(?,?,?,?,?)",
                 (body.username, pw_hash, body.role, body.language, now()))
    c.db.audit("user_created", u, "", f"{body.username} {body.role}")
    return {"ok": True, "id": cur.lastrowid}


def _admins_left(c, excluding: int) -> int:
    return c.db.one("SELECT COUNT(*) AS n FROM users WHERE role='admin' AND disabled=0 AND id<>?", (excluding,))["n"]


@router.patch("/users/{uid}")
async def user_patch(uid: int, body: UserPatch, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    row = c.db.one("SELECT * FROM users WHERE id=?", (uid,))
    if row is None:
        raise ApiError(404, "not_found")
    demote = (body.role and body.role != "admin") or body.disabled
    if row["role"] == "admin" and demote and _admins_left(c, uid) == 0:
        raise ApiError(409, "last_admin")
    # Validate everything before the first write: a rejected request must not leave a partial change (B-12).
    if body.password is not None and not password_ok(body.password):
        raise ApiError(422, "weak_password")
    pw_hash = await asyncio.to_thread(hash_password, body.password) if body.password is not None else None
    if body.role:
        c.db.x("UPDATE users SET role=? WHERE id=?", (body.role, uid))
    if body.disabled is not None:
        c.db.x("UPDATE users SET disabled=? WHERE id=?", (1 if body.disabled else 0, uid))
        if body.disabled:
            c.db.x("DELETE FROM sessions WHERE user_id=?", (uid,))
    if pw_hash is not None:
        c.db.x("UPDATE users SET pw_hash=? WHERE id=?", (pw_hash, uid))
        c.db.x("DELETE FROM sessions WHERE user_id=?", (uid,))
    c.db.audit("user_changed", u, "", f"{row['username']} {body.model_dump(exclude_none=True, exclude={'password'})}")
    return {"ok": True}


@router.delete("/users/{uid}")
async def user_delete(uid: int, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    row = c.db.one("SELECT * FROM users WHERE id=?", (uid,))
    if row is None:
        raise ApiError(404, "not_found")
    if uid == u["id"]:
        raise ApiError(409, "cannot_delete_self")
    if row["role"] == "admin" and _admins_left(c, uid) == 0:
        raise ApiError(409, "last_admin")
    c.db.x("DELETE FROM users WHERE id=?", (uid,))
    c.db.audit("user_deleted", u, "", row["username"])
    return {"ok": True}


# ---- devices -------------------------------------------------------------------------------------------------
def _dev_or_404(c, device_id: str):
    if not P.DEVICE_ID_RE.match(device_id):
        raise ApiError(404, "not_found")
    row = c.manager.device_row(device_id)
    if row is None:
        raise ApiError(404, "not_found")
    return row


@router.get("/devices")
async def devices(request: Request, _u: dict = Depends(viewer)):
    return {"devices": ctx(request).manager.all_summaries()}


@router.get("/devices/{device_id}")
async def device(device_id: str, request: Request, _u: dict = Depends(viewer)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    return c.manager.summary(device_id)


@router.post("/devices/{device_id}/adopt")
async def device_adopt(device_id: str, body: AdoptIn, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    if not P.DEVICE_ID_RE.match(device_id):
        raise ApiError(422, "invalid_device_id")
    err = validate_rest_url(body.rest_url)
    if err:
        raise ApiError(422, err)
    if bool(body.rest_url) != bool(body.api_token):
        raise ApiError(422, "rest_url_and_token_required_together")
    r = await c.manager.adopt(device_id, body.name, body.rest_url, body.api_token, u)
    if "error" in r:
        raise ApiError(409, r.pop("error"), **r)
    return r


@router.patch("/devices/{device_id}")
async def device_patch(device_id: str, body: DevicePatch, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    if body.name:
        c.db.x("UPDATE devices SET name=? WHERE device_id=?", (body.name, device_id))
        c.db.audit("device_renamed", u, device_id, body.name)
    c.manager.publish_device(device_id)
    return c.manager.summary(device_id)


@router.delete("/devices/{device_id}")
async def device_forget(device_id: str, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    c.manager.forget(device_id, u)
    return {"ok": True}


@router.post("/devices/{device_id}/sync")
async def device_sync(device_id: str, request: Request, _u: dict = Depends(operator)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    c.manager.request_sync(device_id, "manual")
    return {"ok": True}


@router.post("/devices/{device_id}/commands")
async def device_command(device_id: str, body: CommandIn, request: Request, u: dict = Depends(operator)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    spec = P.CommandSpec(body.command, body.object_id, body.duration_s, body.mode)
    return await c.manager.command(device_id, spec, u)


@router.get("/commands")
async def commands(request: Request, device_id: str = "", limit: int = 50, _u: dict = Depends(viewer)):
    limit = max(1, min(limit, 500))
    c = ctx(request)
    q = """SELECT c.*, u.username FROM commands c LEFT JOIN users u ON u.id=c.user_id"""
    args: list = []
    if device_id:
        q += " WHERE c.device_id=?"
        args.append(device_id)
    rows = c.db.q(q + " ORDER BY c.created_at DESC, c.request_id DESC LIMIT ?", args + [limit])
    return {"commands": [dict(r) | {"args": json.loads(r["args"])} for r in rows]}


# ---- configuration -------------------------------------------------------------------------------------------
@router.get("/devices/{device_id}/config")
async def device_config(device_id: str, request: Request, _u: dict = Depends(viewer)):
    c = ctx(request)
    row = _dev_or_404(c, device_id)
    d = c.db.one("SELECT * FROM config_drafts WHERE device_id=?", (device_id,))
    meta = {r["zone_id"]: {k: r[k] for k in ("flow_lpm", "area_m2", "color")} |
            {"map_points": json.loads(r["map_points"]) if r["map_points"] else None}
            for r in c.db.q("SELECT * FROM zone_meta WHERE device_id=?", (device_id,))}
    return {
        "reported": {"revision": row["reported_revision"],
                     "config": json.loads(row["reported_config"]) if row["reported_config"] else None,
                     "at": row["reported_config_at"]},
        "inventory": json.loads(row["reported_inventory"]) if row["reported_inventory"] else None,
        "draft": None if d is None else {
            "base_revision": d["base_revision"], "status": d["status"], "detail": d["detail"],
            "attempts": d["attempts"], "updated_at": d["updated_at"],
            "config": json.loads(d["config"]), "base_config": json.loads(d["base_config"])},
        "zone_meta": meta,
    }


@router.put("/devices/{device_id}/config/draft")
async def draft_save(device_id: str, body: DraftIn, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    try:
        if any(len(json.dumps(x, allow_nan=False)) > 24 * 1024 for x in (body.config, body.base_config)):
            raise ApiError(413, "payload_too_large")
    except ValueError:  # NaN or Infinity: no controller could read it
        raise ApiError(422, "invalid_draft") from None
    inv = json.loads(c.manager.device_row(device_id)["reported_inventory"] or "{}")
    errors = sensors.config_errors(body.config, (inv.get("hard_limits") or {}).get("max_sensors", 8))
    if errors:
        raise ApiError(422, "invalid_draft", fields=errors[:32])
    r = c.manager.save_draft(device_id, body.config, body.base_revision, u, body.base_config)
    if "error" in r:
        raise ApiError(409, r.pop("error"), **r)
    c.manager.publish_device(device_id)
    return r


@router.post("/devices/{device_id}/config/draft/apply")
async def draft_apply(device_id: str, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    r = await c.manager.apply_draft(device_id, u)
    if "error" in r:
        raise ApiError(409 if r["error"] != "invalid_config" else 422, r.pop("error"), **r)
    return r


@router.post("/devices/{device_id}/config/draft/rebase")
async def draft_rebase(device_id: str, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    r = c.manager.rebase_draft(device_id, u)
    if "error" in r:
        raise ApiError(409, r.pop("error"))
    c.manager.publish_device(device_id)
    return r


@router.delete("/devices/{device_id}/config/draft")
async def draft_discard(device_id: str, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    r = c.manager.discard_draft(device_id, u)
    if "error" in r:
        raise ApiError(409, r.pop("error"))
    c.manager.publish_device(device_id)
    return {"ok": True}


@router.put("/devices/{device_id}/zones/{zone_id}/meta")
async def zone_meta(device_id: str, zone_id: int, body: ZoneMetaIn, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    if not 1 <= zone_id <= 999:
        raise ApiError(404, "not_found")
    pts = None
    if body.map_points is not None:
        if any(len(p) != 2 or not all(0.0 <= v <= 1.0 for v in p) for p in body.map_points):
            raise ApiError(422, "map_points_range")
        pts = json.dumps(body.map_points)
    c.db.x("""INSERT INTO zone_meta(device_id,zone_id,flow_lpm,area_m2,color,map_points) VALUES(?,?,?,?,?,?)
              ON CONFLICT(device_id,zone_id) DO UPDATE SET flow_lpm=excluded.flow_lpm, area_m2=excluded.area_m2,
              color=excluded.color, map_points=excluded.map_points""",
           (device_id, zone_id, body.flow_lpm, body.area_m2, body.color, pts))
    c.db.audit("zone_meta", u, device_id, f"zone {zone_id}")
    return {"ok": True}


# ---- history, runs, stats, calendar ------------------------------------------------------------------------
@router.get("/events")
async def events(request: Request, device_id: str = "", type: str = "", limit: int = 100, offset: int = 0,
           _u: dict = Depends(viewer)):
    c = ctx(request)
    limit, offset = max(1, min(limit, 500)), max(0, offset)
    where, args = [], []
    if device_id:
        where.append("device_id=?")
        args.append(device_id)
    if type:
        where.append("type=?")
        args.append(type)
    # Only constant fragments are concatenated; all values are bound parameters.
    q = "SELECT * FROM events" + (" WHERE " + " AND ".join(where) if where else "")  # noqa: S608
    rows = c.db.q(q + " ORDER BY COALESCE(utc, received_at) DESC, seq DESC LIMIT ? OFFSET ?", args + [limit, offset])
    return {"events": [dict(r) for r in rows]}


@router.get("/history/gaps")
async def gaps(request: Request, device_id: str = "", _u: dict = Depends(viewer)):
    c = ctx(request)
    q, args = "SELECT * FROM history_gaps", []
    if device_id:
        q += " WHERE device_id=?"
        args.append(device_id)
    return {"gaps": [dict(r) for r in c.db.q(q + " ORDER BY detected_at DESC LIMIT 200", args)]}


@router.get("/runs")
async def runs(request: Request, device_id: str = "", t_from: int = 0, t_to: int = 0, limit: int = 200,
         _u: dict = Depends(viewer)):
    c = ctx(request)
    t_to = t_to or now() + 86400
    q, args = "SELECT * FROM runs WHERE ended_utc >= ? AND ended_utc < ?", [t_from, t_to]
    if device_id:
        q += " AND device_id=?"
        args.append(device_id)
    rows = c.db.q(q + " ORDER BY ended_utc DESC LIMIT ?", args + [max(1, min(limit, 2000))])
    return {"runs": [dict(r) for r in rows]}


@router.get("/stats")
async def stats_ep(request: Request, t_from: int = 0, t_to: int = 0, group: str = "day", device_id: str = "",
             _u: dict = Depends(viewer)):
    if group not in ("day", "week", "month"):
        raise ApiError(422, "group")
    c = ctx(request)
    t_to = t_to or now() + 1
    t_from = t_from or t_to - 30 * 86400
    if not (0 <= t_from < t_to <= TS_MAX):
        raise ApiError(422, "range")
    tz = c.db.get_setting("timezone", "Europe/Warsaw")

    def read() -> dict:
        with c.db.reader() as db:
            return stats.stats(db, t_from, t_to, group, device_id or None, tz)

    return await asyncio.to_thread(read)


@router.get("/devices/{device_id}/sensors/{sensor_id}/history")
async def sensor_history(device_id: str, sensor_id: int, request: Request, t_from: int = 0, t_to: int = 0, series: int = 0,
                         _u: dict = Depends(viewer)):
    c = ctx(request)
    _dev_or_404(c, device_id)
    t_to = t_to or now() + 1
    t_from = t_from or t_to - 86400
    if not (0 <= t_from < t_to <= min(TS_MAX, t_from + CALENDAR_MAX_DAYS * 86400)):
        raise ApiError(422, "range")
    names = {zid: z["name"] for zid, z in c.manager.zone_names(device_id).items()}
    now_is = next(((s["type"], s["unit"]) for s in c.manager.summary(device_id)["sensors"] if s["id"] == sensor_id), None)

    def read() -> dict:
        with c.db.reader() as db:
            return sensors.history(db, device_id, sensor_id, t_from, t_to, names, now_is, series)

    return await asyncio.to_thread(read)


@router.get("/calendar")
async def calendar_ep(request: Request, t_from: int = 0, t_to: int = 0, device_id: str = "", _u: dict = Depends(viewer)):
    t_from = t_from or now() - 7 * 86400
    t_to = t_to or t_from + 35 * 86400
    # Bounded: the calendar expands programs day by day (and datetime overflows past year 9999).
    if not (0 < t_from < t_to <= t_from + CALENDAR_MAX_DAYS * 86400) or t_to > TS_MAX:
        raise ApiError(422, "range")
    return stats.calendar(ctx(request).db, t_from, t_to, device_id or None)


# ---- alarms & notifications ----------------------------------------------------------------------------------
@router.get("/alarms")
async def alarms(request: Request, active: int = 1, _u: dict = Depends(viewer)):
    c = ctx(request)
    q = "SELECT * FROM alarms" + (" WHERE active=1 OR acked=0" if active else "")  # noqa: S608 - constant
    return {"alarms": [dict(r) for r in c.db.q(q + " ORDER BY raised_at DESC LIMIT 500")]}


@router.post("/alarms/{alarm_id}/ack")
async def alarm_ack(alarm_id: int, request: Request, u: dict = Depends(operator)):
    c = ctx(request)
    a = c.db.one("SELECT * FROM alarms WHERE id=?", (alarm_id,))
    if a is None:
        raise ApiError(404, "not_found")
    if a["source"] == "server":
        c.manager.write_alarms("UPDATE alarms SET acked=1 WHERE id=?", (alarm_id,))
        c.db.audit("alarm_ack", u, a["device_id"], a["code"])
        return {"ok": True}
    if a["cleared_at"] is not None:
        # The controller no longer lists this alarm (its alarm list lives in RAM and a restart empties it), so there
        # is nothing to acknowledge there: forwarding would only return not_found and the record would stay open.
        c.manager.write_alarms("UPDATE alarms SET acked=1 WHERE id=?", (alarm_id,))
        c.db.audit("alarm_ack", u, a["device_id"], f"{a['code']} cleared_on_device")
        return {"ok": True}
    # Device alarms are acknowledged on the controller (acknowledging never arms it).
    r = await c.manager.command(a["device_id"], P.CommandSpec("ack", a["device_alarm_id"]), u)
    if r["status"] in ("ok", "duplicate") or (r["status"] == "rejected" and r.get("result") == "not_found"):
        # not_found: the controller dropped the alarm before the server noticed; the sync marks it cleared, and the
        # next acknowledgement is then recorded on the server.
        c.manager.request_sync(a["device_id"], "alarm_ack")
    return r


@router.get("/notifications")
async def notifications(request: Request, limit: int = 100, _u: dict = Depends(viewer)):
    c = ctx(request)
    rows = c.db.q("SELECT * FROM notifications ORDER BY id DESC LIMIT ?", (max(1, min(limit, 500)),))
    unread = c.db.one("SELECT COUNT(*) AS n FROM notifications WHERE read=0")["n"]
    return {"notifications": [dict(r) for r in rows], "unread": unread}


@router.post("/notifications/read")
async def notifications_read(body: ReadIn, request: Request, _u: dict = Depends(operator)):
    # The read state is shared by all users: a viewer must not clear critical alarms for operators (audit B-8).
    c = ctx(request)
    if body.all:
        c.db.x("UPDATE notifications SET read=1")
    elif body.ids:
        # Placeholders only ("?,?,..."); the ids are bound parameters.
        c.db.x(f"UPDATE notifications SET read=1 WHERE id IN ({','.join('?' * len(body.ids))})", body.ids)  # noqa: S608
    return {"ok": True}


# ---- settings, weather ---------------------------------------------------------------------------------------
def _mask_url(url: str) -> str:
    """Webhook URLs usually carry a secret (path id, token, topic): non-admins only see where they point."""
    if not url:
        return ""
    parts = urlsplit(url)
    return f"{parts.scheme}://{parts.hostname or ''}/…" if parts.scheme and parts.hostname else "…"


def _settings_out(c, role: str = "admin") -> dict:
    notifications = dict(c.db.get_setting("notifications", {"webhook_url": "", "min_level": "warning"}))
    if role != "admin":
        notifications["webhook_url"] = _mask_url(str(notifications.get("webhook_url", "")))
    return {"water_price_per_m3": c.db.get_setting("water_price_per_m3", None),
            "currency": c.db.get_setting("currency", "PLN"),
            "timezone": c.db.get_setting("timezone", "Europe/Warsaw"),
            "retention_days": c.db.get_setting("retention_days", 0),
            "notifications": notifications,
            "weather": weather.config(c.db)}


@router.get("/settings")
async def settings_get(request: Request, u: dict = Depends(viewer)):
    return _settings_out(ctx(request), u["role"])


@router.put("/settings")
async def settings_put(body: SettingsIn, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    try:
        ZoneInfo(body.timezone)
    except (ZoneInfoNotFoundError, ValueError, OSError):  # OSError: "Europe" is a directory of the database
        raise ApiError(422, "timezone") from None
    n = body.notifications
    url = str(n.get("webhook_url", "") or "")
    if not valid_webhook(url) or len(url) > 300 or n.get("min_level", "warning") not in ("info", "warning", "critical"):
        raise ApiError(422, "notifications")
    w = {**weather.DEFAULTS, **{k: v for k, v in body.weather.items() if k in weather.DEFAULTS}}
    try:
        # Explicit checks (not assert: python -O would remove them).
        if w["latitude"] is not None:
            w["latitude"] = float(w["latitude"])
            if not -90 <= w["latitude"] <= 90:
                raise ValueError("latitude")
        if w["longitude"] is not None:
            w["longitude"] = float(w["longitude"])
            if not -180 <= w["longitude"] <= 180:
                raise ValueError("longitude")
        for k in ("reference_et0_mm", "rain_skip_mm", "frost_c"):
            w[k] = float(w[k])
        if not all(math.isfinite(v) for v in w.values() if isinstance(v, float)):
            raise ValueError("not a number")
        w["enabled"] = bool(w["enabled"])
    except (TypeError, ValueError):
        raise ApiError(422, "weather") from None
    if w["enabled"] and (w["latitude"] is None or w["longitude"] is None):
        raise ApiError(422, "weather_coordinates_required")
    c.db.set_setting("water_price_per_m3", body.water_price_per_m3)
    c.db.set_setting("currency", body.currency)
    c.db.set_setting("timezone", body.timezone)
    c.db.set_setting("retention_days", body.retention_days)
    c.db.set_setting("notifications", {"webhook_url": url, "min_level": n.get("min_level", "warning")})
    c.db.set_setting("weather", w)
    c.db.audit("settings_changed", u)
    return _settings_out(c)


@router.get("/weather")
async def weather_get(request: Request, _u: dict = Depends(viewer)):
    return weather.cached(ctx(request).db)


@router.post("/weather/refresh")
async def weather_refresh(request: Request, _u: dict = Depends(admin)):
    c = ctx(request)
    try:
        return await weather.fetch(c.db, c.weather_transport)
    except Exception as e:  # noqa: BLE001 - provider errors are reported, not raised
        raise ApiError(502, "weather_unavailable", detail=type(e).__name__) from e


@router.post("/weather/drafts")
async def weather_drafts(body: WeatherDraftsIn, request: Request, u: dict = Depends(admin)):
    """Creates configuration drafts with the given adjust_pct; they are applied only by an explicit apply."""
    c = ctx(request)
    out = {}
    for dev in body.device_ids:
        row = c.manager.device_row(dev) if P.DEVICE_ID_RE.match(dev) else None
        if not row or not row["adopted"] or not row["reported_config"]:
            out[dev] = "no_reported_config"
            continue
        d = c.db.one("SELECT config, base_revision FROM config_drafts WHERE device_id=?", (dev,))
        if d and d["base_revision"] != row["reported_revision"]:
            out[dev] = "draft_conflict"  # someone's edit waits for a decision: never replace it (audit S-12)
            continue
        if d:
            cfg, base = json.loads(d["config"]), d["base_revision"]
        else:
            cfg, base = json.loads(row["reported_config"]), row["reported_revision"]
        cfg["adjust_pct"] = body.adjust_pct
        r = c.manager.save_draft(dev, cfg, base, u)
        out[dev] = "draft_saved" if r.get("ok") else r.get("error", "error")
        c.manager.publish_device(dev)
    return {"results": out}


# ---- garden map ----------------------------------------------------------------------------------------------
_IMAGE_TYPES = {"image/png": b"\x89PNG", "image/jpeg": b"\xff\xd8\xff", "image/webp": b"RIFF"}


async def _read_body(request: Request, limit: int) -> bytes:
    cl = request.headers.get("content-length")
    if cl and cl.isdigit() and int(cl) > limit:
        raise ApiError(413, "payload_too_large")
    buf = bytearray()
    async for chunk in request.stream():
        buf += chunk
        if len(buf) > limit:
            raise ApiError(413, "payload_too_large")
    return bytes(buf)


@router.get("/map")
async def map_meta(request: Request, _u: dict = Depends(viewer)):
    c = ctx(request)
    r = c.db.one("SELECT image_type, updated_at, length(image) AS size FROM garden_map WHERE id=1")
    zones = []
    for d in c.db.q("SELECT device_id, reported_config FROM devices WHERE adopted=1"):
        names = c.manager.zone_names(d["device_id"])
        try:
            cfg = json.loads(d["reported_config"] or "{}")
        except ValueError:
            cfg = {}
        rt = c.manager.rt.get(d["device_id"])
        nxt = stats.zone_next(cfg, {pid: p.get("next_run") for pid, p in rt.programs.items()} if rt else {})
        past = stats.zone_history(c.db, d["device_id"], stats.tz_or_utc((cfg.get("time") or {}).get("tz_name")), now())
        meta = {m["zone_id"]: m for m in c.db.q("SELECT * FROM zone_meta WHERE device_id=?", (d["device_id"],))}
        for zid in sorted(set(names) | set(meta)):
            m = meta.get(zid)
            zones.append({"device_id": d["device_id"], "zone_id": zid, "name": names.get(zid, {}).get("name", f"#{zid}"),
                          "enabled": names.get(zid, {}).get("enabled", True),
                          "color": m["color"] if m else None, "flow_lpm": m["flow_lpm"] if m else None,
                          "area_m2": m["area_m2"] if m else None, "history": past.get(zid), "next": nxt.get(zid),
                          "map_points": json.loads(m["map_points"]) if m and m["map_points"] else None})
    return {"has_image": bool(r and r["size"]), "image_type": r["image_type"] if r else "",
            "updated_at": r["updated_at"] if r else None, "zones": zones}


@router.get("/map/image")
async def map_image(request: Request, _u: dict = Depends(viewer)):
    r = ctx(request).db.one("SELECT image, image_type FROM garden_map WHERE id=1")
    if not r or not r["image"]:
        raise ApiError(404, "not_found")
    return Response(r["image"], media_type=r["image_type"], headers={"Cache-Control": "no-store"})


@router.put("/map/image")
async def map_upload(request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    ctype = request.headers.get("content-type", "").split(";")[0].strip().lower()
    if ctype not in _IMAGE_TYPES:
        raise ApiError(415, "unsupported_media_type", allowed=list(_IMAGE_TYPES))
    data = await _read_body(request, UPLOAD_MAX)
    if not data.startswith(_IMAGE_TYPES[ctype]) or (ctype == "image/webp" and data[8:12] != b"WEBP"):
        raise ApiError(422, "image_content_mismatch")
    c.db.x("""INSERT INTO garden_map(id,image,image_type,updated_at) VALUES(1,?,?,?)
              ON CONFLICT(id) DO UPDATE SET image=excluded.image, image_type=excluded.image_type,
              updated_at=excluded.updated_at""", (data, ctype, now()))
    c.db.audit("map_image", u)
    return {"ok": True, "size": len(data)}


# ---- backups, firmware, audit, system ------------------------------------------------------------------------
@router.get("/backups")
async def backups_list(request: Request, _u: dict = Depends(admin)):
    c = ctx(request)
    files = sorted(backup.backups_dir(c.settings.data_dir).glob("gcserver-*.sqlite"), reverse=True)
    return {"backups": [{"name": f.name, "size": f.stat().st_size, "mtime": int(f.stat().st_mtime)} for f in files[:100]],
            "restore_pending": (c.settings.data_dir / "restore-pending.sqlite").exists()}


@router.post("/backups")
async def backup_create(request: Request, secrets: int = 0, u: dict = Depends(admin)):
    c = ctx(request)
    p = await asyncio.to_thread(backup.create, c.db, c.settings.data_dir, bool(secrets))
    c.db.audit("backup_created", u, "", p.name)
    return {"ok": True, "name": p.name}


@router.get("/backups/{name}")
async def backup_download(name: str, request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    d = backup.backups_dir(c.settings.data_dir)
    if "\0" in name:
        raise ApiError(404, "not_found")
    p = (d / name).resolve()
    if p.parent != d.resolve() or not p.name.startswith("gcserver-") or not p.exists():
        raise ApiError(404, "not_found")
    c.db.audit("backup_downloaded", u, "", name)
    return FileResponse(p, media_type="application/vnd.sqlite3", filename=name)


@router.post("/backups/restore")
async def backup_restore(request: Request, u: dict = Depends(admin)):
    c = ctx(request)
    cl = request.headers.get("content-length")
    if cl and cl.isdigit() and int(cl) > RESTORE_MAX:
        raise ApiError(413, "payload_too_large")
    # Streamed to disk (not held in memory) and validated in a worker thread (audit B-12).
    fd, tmp = tempfile.mkstemp(dir=str(c.settings.data_dir), suffix=".upload")
    size = 0
    try:
        with os.fdopen(fd, "wb") as f:
            async for chunk in request.stream():
                size += len(chunk)
                if size > RESTORE_MAX:
                    raise ApiError(413, "payload_too_large")
                f.write(chunk)
    except BaseException:
        os.unlink(tmp)
        raise
    err = await asyncio.to_thread(backup.stage_restore, Path(tmp), c.settings.data_dir)
    if err:
        raise ApiError(422, err)
    c.db.audit("backup_restore_staged", u)
    return {"ok": True, "restart_required": True}


@router.get("/firmware")
async def firmware_list(request: Request, _u: dict = Depends(viewer)):
    c = ctx(request)
    return firmware.listing(c.db, c.manager.fw_jobs)


@router.get("/firmware/releases")
async def firmware_releases(request: Request, refresh: int = 0, _u: dict = Depends(admin)):
    """Firmware releases of GC_RELEASES_REPO that can be imported (ADR-039), newest version first. Queries the GitHub
    API only for an admin and at most every 10 minutes (refresh=1: every 30 s); `imported` marks releases whose
    controller image is already in the registry as verified."""
    c = ctx(request)
    data, fetched_at = await c.release_cache.get(c.settings.releases_repo, c.release_transport, refresh == 1)
    if "error" in data:
        extra = dict(data)
        raise ApiError(502, extra.pop("error"), **extra)
    imported = {r["release_tag"] for r in c.db.q(
        "SELECT release_tag FROM firmware_images WHERE verified=1 AND kind='controller'")}
    return {"repo": c.settings.releases_repo, "fetched_at": fetched_at,
            "releases": [{**r, "imported": r["tag"] in imported} for r in data["releases"]]}


class FirmwareImport(BaseModel):
    tag: str = Field(min_length=2, max_length=64)


@router.post("/firmware/import")
async def firmware_import(body: FirmwareImport, request: Request, u: dict = Depends(admin)):
    """Imports the controller image of a GitHub release (verified against its SHA256SUMS, ADR-034)."""
    c = ctx(request)
    r = await firmware.import_release(c.db, c.settings.data_dir, c.settings.releases_repo, body.tag.strip(), u,
                                      c.release_transport)
    if "error" in r:
        raise ApiError(422, r.pop("error"), **r)
    return r


class FirmwareSend(BaseModel):
    image_id: int = Field(ge=1)
    allow_downgrade: bool = False  # an older version may reject the configuration (ADR-057): confirmed separately


@router.post("/devices/{device_id}/firmware", status_code=202)
async def firmware_send(device_id: str, body: FirmwareSend, request: Request, u: dict = Depends(admin)):
    """Sends a verified controller image to one controller (OTA). The controller must be disarmed and idle and
    the server's token needs the firmware permission (set when the token was created on the controller)."""
    c = ctx(request)
    if c.manager.device_row(device_id) is None:
        raise ApiError(404, "not_found")
    # Reserved before the first await: a second click must not start a second upload (audit S-15).
    if device_id in c.manager.fw_checking or c.manager.fw_jobs.get(device_id, {}).get("state") == "uploading":
        raise ApiError(409, "update_in_progress")
    c.manager.fw_checking.add(device_id)
    try:
        spec, err = await firmware.precheck(c.manager, c.db, device_id, body.image_id)
        if err:
            code = err.pop("error")
            raise ApiError(404 if code == "not_found" else 409, code, **err)
        if firmware.is_older(spec["version"], spec["from_version"]) and not body.allow_downgrade:
            raise ApiError(409, "downgrade_not_confirmed", version=spec["version"], from_version=spec["from_version"])
        c.manager.fw_jobs[device_id] = firmware.new_job(spec)
    finally:
        c.manager.fw_checking.discard(device_id)
    c.manager.spawn(firmware.upload(c.manager, c.settings.data_dir, device_id, spec, u), "firmware_upload")
    c.db.audit("firmware_send", u, device_id, spec["version"])
    return {"ok": True, "job": c.manager.fw_jobs[device_id]}


@router.post("/firmware")
async def firmware_upload(request: Request, notes: str = "", u: dict = Depends(admin)):
    c = ctx(request)
    data = await _read_body(request, firmware.MAX_IMAGE)
    r = await asyncio.to_thread(firmware.store, c.db, c.settings.data_dir, data, notes, u)
    if "error" in r:
        raise ApiError(422, r.pop("error"), **r)
    return r


@router.delete("/firmware/{image_id}")
async def firmware_delete(image_id: int, request: Request, u: dict = Depends(admin)):
    """Removes an image from the registry and the data directory (Settings -> Firmware). Refused while the image is
    being sent to a controller; firmware already installed on controllers is not affected."""
    c = ctx(request)
    r = c.db.one("SELECT * FROM firmware_images WHERE id=?", (image_id,))
    if r is None:
        raise ApiError(404, "not_found")
    if any(j.get("state") == "uploading" and j.get("image_id") == image_id for j in c.manager.fw_jobs.values()):
        raise ApiError(409, "image_in_use")
    (c.settings.data_dir / "firmware" / r["filename"]).unlink(missing_ok=True)
    c.db.x("DELETE FROM firmware_images WHERE id=?", (image_id,))
    c.db.audit("firmware_deleted", u, "", r["version"])
    return {"ok": True}


@router.get("/audit")
async def audit(request: Request, limit: int = 200, _u: dict = Depends(admin)):
    rows = ctx(request).db.q("SELECT * FROM audit ORDER BY id DESC LIMIT ?", (max(1, min(limit, 2000)),))
    return {"audit": [dict(r) for r in rows]}


@router.get("/system")
async def system(request: Request, _u: dict = Depends(viewer)):
    c = ctx(request)
    m = c.mqtt
    db_size = c.settings.data_dir.joinpath("gcserver.sqlite")
    return {
        "version": __version__, "uptime_s": int(time.monotonic() - c.started),
        "mqtt": {"enabled": c.settings.mqtt_enabled, "connected": bool(m and m.connected),
                 "host": c.settings.mqtt_host, "port": c.settings.mqtt_port, "base_topics": c.settings.base_topics,
                 "last_error": m.last_error if m else "", "connects": m.connects if m else 0},
        "ws_clients": c.hub.clients, "db_bytes": db_size.stat().st_size if db_size.exists() else 0,
        "protocol": P.SUPPORTED_PROTO, "ota_available": firmware.OTA_AVAILABLE,
    }


# ---- WebSocket -----------------------------------------------------------------------------------------------
CALENDAR_MAX_DAYS = 400
TS_MAX = 4102444800  # 2100-01-01
WS_RECHECK_S = 5   # a revoked session (logout, disabled/deleted user, password change, expiry) loses the feed
WS_PING_S = 25
WS_SEND_TIMEOUT_S = 20  # a client that takes nothing for this long is closed; it connects again and reloads


async def ws_endpoint(websocket: WebSocket) -> None:
    c = websocket.app.state.ctx
    origin = websocket.headers.get("origin", "")
    host = websocket.headers.get("host", "")
    # The HTTP middleware does not see WebSocket requests: Host and Origin are checked here.
    if not c.settings.host_allowed(host) or (origin and origin.split("://", 1)[-1] != host):
        await websocket.close(code=1008)
        return
    token = websocket.cookies.get(SESSION_COOKIE)
    u = _session_user(c, token)
    if u is None:
        await websocket.close(code=1008)
        return
    await websocket.accept()
    q = c.hub.subscribe()

    async def reader() -> None:
        try:
            while True:
                await websocket.receive_text()
        except WebSocketDisconnect:
            pass

    rtask = asyncio.create_task(reader())
    try:
        await websocket.send_text(json.dumps({"type": "hello", "data": {"devices": c.manager.all_summaries()}},
                                             default=str))
        checked = last_sent = time.monotonic()
        while not rtask.done():
            try:
                msg = await asyncio.wait_for(q.get(), timeout=WS_RECHECK_S)
            except asyncio.TimeoutError:
                msg = ""
            if msg is None:
                break
            t = time.monotonic()
            if t - checked >= WS_RECHECK_S:
                checked = t
                if _session_user(c, token, touch=False) is None:
                    await websocket.close(code=1008)
                    break
            if not msg:
                if t - last_sent < WS_PING_S:
                    continue
                msg = json.dumps({"type": "ping", "data": int(time.time())})
            await asyncio.wait_for(websocket.send_text(msg), timeout=WS_SEND_TIMEOUT_S)
            last_sent = t
    except (WebSocketDisconnect, RuntimeError, asyncio.TimeoutError):
        pass
    finally:
        c.hub.unsubscribe(q)
        rtask.cancel()
        try:
            await websocket.close()
        except RuntimeError:
            pass
