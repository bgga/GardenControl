"""Application factory: lifespan (database, MQTT link, background tasks), middleware, static PWA."""
from __future__ import annotations

import asyncio
import logging
import os
import secrets
import time
from contextlib import asynccontextmanager

import httpx
from fastapi import FastAPI, Request
from fastapi.exceptions import RequestValidationError
from fastapi.responses import FileResponse, JSONResponse, Response

from . import __version__, backup, firmware, weather
from .api import ApiError, api_error_handler, invalid_request_handler, router, ws_endpoint
from .db import Database, now
from .hub import Hub
from .manager import Manager
from .mqtt_link import MqttLink
from .notify import Notifier
from .security import LoginThrottle, SetupCode
from .settings import Settings

log = logging.getLogger("gcserver")

CSP = ("default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; "
       "connect-src 'self'; font-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; "
       "form-action 'self'; manifest-src 'self'; worker-src 'self'")
BODY_LIMIT = 1024 * 1024
BACKUP_RETRY_S = 3600.0
# Routes that stream their body and enforce their own, larger caps. Exact routes only: a prefix would also exempt JSON
# routes below it, whose body FastAPI reads as a whole before it checks the session (audit S-3).
UPLOAD_ROUTES = frozenset({("POST", "/api/firmware"), ("PUT", "/api/map/image"), ("POST", "/api/backups/restore")})


class BodyLimit:
    """Pure ASGI middleware: bounds the request body by counting the bytes actually received, so a chunked request
    (no Content-Length) cannot make the application buffer an unbounded body before validation. The body (at most
    `limit` bytes) is read here and replayed to the application. Upload endpoints enforce their own, larger caps."""

    def __init__(self, app, limit: int, exempt: frozenset[tuple[str, str]]):
        self.app = app
        self.limit = limit
        self.exempt = exempt

    async def __call__(self, scope, receive, send):
        if scope["type"] != "http" or scope["method"] in ("GET", "HEAD", "OPTIONS") \
                or (scope["method"], scope["path"]) in self.exempt:
            await self.app(scope, receive, send)
            return
        chunks: list[bytes] = []
        size = 0
        while True:
            msg = await receive()
            if msg["type"] == "http.disconnect":
                return
            body = msg.get("body", b"")
            size += len(body)
            if size > self.limit:
                await JSONResponse({"error": "payload_too_large"}, status_code=413,
                                   headers={"Connection": "close", "Cache-Control": "no-store"})(scope, receive, send)
                return
            chunks.append(body)
            if not msg.get("more_body", False):
                break
        pending = [{"type": "http.request", "body": b"".join(chunks), "more_body": False}]

        async def replay():
            return pending.pop() if pending else await receive()

        await self.app(scope, replay, send)


class Ctx:
    def __init__(self, settings: Settings, db: Database, hub: Hub, manager: Manager):
        self.settings = settings
        self.db = db
        self.hub = hub
        self.manager = manager
        self.mqtt: MqttLink | None = None
        self.setup: SetupCode | None = None
        self.throttle = LoginThrottle()
        self.started = time.monotonic()
        self.weather_transport: httpx.AsyncBaseTransport | None = None
        self.release_transport: httpx.AsyncBaseTransport | None = None  # GitHub releases (tests: mock)
        self.release_cache = firmware.ReleaseCache()  # firmware release list (Settings -> Firmware)


def create_app(settings: Settings, rest_transport: httpx.AsyncBaseTransport | None = None,
               weather_transport: httpx.AsyncBaseTransport | None = None,
               notify_transport: httpx.AsyncBaseTransport | None = None,
               release_transport: httpx.AsyncBaseTransport | None = None,
               background: bool = True) -> FastAPI:

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        settings.data_dir.mkdir(parents=True, exist_ok=True)
        try:
            settings.data_dir.chmod(0o700)
        except OSError:
            pass
        db_path = settings.data_dir / "gcserver.sqlite"
        if backup.apply_pending(settings.data_dir, db_path):
            log.warning("database restored from a staged backup")
        db = Database(db_path)
        hub = Hub()
        mgr = Manager(settings, db, hub, rest_transport)
        mgr.notifier = Notifier(db, notify_transport)
        c = Ctx(settings, db, hub, mgr)
        c.weather_transport = weather_transport
        c.release_transport = release_transport
        app.state.ctx = c
        if db.one("SELECT COUNT(*) AS n FROM users")["n"] == 0:
            c.setup = SetupCode()
            banner = f"GardenControl Server SETUP CODE: {c.setup.code}  (valid 30 minutes; create the admin account in the UI)"
            print("=" * len(banner) + "\n" + banner + "\n" + "=" * len(banner), flush=True)
        tasks: list[asyncio.Task] = []
        if settings.mqtt_enabled:
            cid = settings.mqtt_client_id or db.get_setting("mqtt_client_id")
            if not cid:
                cid = "gcserver-" + secrets.token_hex(4)
                db.set_setting("mqtt_client_id", cid)
            c.mqtt = MqttLink(settings, cid, mgr.on_mqtt, lambda up: hub.publish("system", {"mqtt_connected": up}))
            mgr.mqtt = c.mqtt
            tasks.append(asyncio.create_task(c.mqtt.run(), name="mqtt"))
        if background:
            await mgr.start()
            tasks.append(asyncio.create_task(_maintenance(c), name="maintenance"))
        log.info("GardenControl Server %s started (data: %s, MQTT: %s)", __version__, settings.data_dir,
                 f"{settings.mqtt_host}:{settings.mqtt_port}" if settings.mqtt_enabled else "disabled")
        try:
            yield
        finally:
            if c.mqtt:
                c.mqtt.stop()
            await mgr.stop()
            for t in tasks:
                t.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            db.close()

    app = FastAPI(title="GardenControl Server", version=__version__, lifespan=lifespan, docs_url=None,
                  redoc_url=None, openapi_url="/api/openapi.json")
    app.add_exception_handler(ApiError, api_error_handler)
    app.add_exception_handler(RequestValidationError, invalid_request_handler)
    for exc in (OverflowError, UnicodeEncodeError):  # a number too large or text that is no text for the database
        app.add_exception_handler(exc, invalid_request_handler)
    app.include_router(router)
    app.add_api_websocket_route("/api/ws", ws_endpoint)

    @app.middleware("http")
    async def guard(request: Request, call_next):
        if not settings.host_allowed(request.headers.get("host", "")):
            return JSONResponse({"error": "forbidden_host"}, status_code=400)
        if request.method not in ("GET", "HEAD", "OPTIONS"):
            origin = request.headers.get("origin")
            if origin and origin.split("://", 1)[-1] != request.headers.get("host", ""):
                return JSONResponse({"error": "forbidden_origin"}, status_code=403)
            cl = request.headers.get("content-length", "")
            if (request.method, request.url.path) not in UPLOAD_ROUTES and cl.isdigit() and int(cl) > BODY_LIMIT:
                return JSONResponse({"error": "payload_too_large"}, status_code=413)
        resp: Response = await call_next(request)
        resp.headers.setdefault("Content-Security-Policy", CSP)
        resp.headers.setdefault("X-Content-Type-Options", "nosniff")
        resp.headers.setdefault("X-Frame-Options", "DENY")
        resp.headers.setdefault("Referrer-Policy", "no-referrer")
        if request.url.path.startswith("/api/"):
            resp.headers.setdefault("Cache-Control", "no-store")
        return resp

    # Added last = outermost: chunked bodies are bounded before any other code reads them (audit B-1).
    app.add_middleware(BodyLimit, limit=BODY_LIMIT, exempt=UPLOAD_ROUTES)

    static = settings.static_dir
    if static is not None and static.is_dir():
        root = os.path.realpath(static)
        index = os.path.join(root, "index.html")

        @app.get("/{path:path}", include_in_schema=False)
        def spa(path: str):  # sync: FastAPI runs it in the thread pool (blocking file system calls)
            if path.startswith("api/"):
                return JSONResponse({"error": "not_found"}, status_code=404)
            # Normalise first, check containment, and only then touch the file system. realpath also resolves
            # symlinks; a NUL byte would make it raise, so such paths fall back to the SPA.
            target = os.path.realpath(os.path.join(root, path)) if path and "\0" not in path else ""
            if target.startswith(root + os.sep) and os.path.isfile(target):
                headers = {"Cache-Control": "no-cache"} if os.path.basename(target) in ("sw.js", "manifest.webmanifest") \
                    else {"Cache-Control": "public, max-age=31536000, immutable"} if "/assets/" in f"/{path}" else {}
                return FileResponse(target, headers=headers)
            if path.startswith("assets/"):
                # A script of an older version, asked for by a page opened before the update. The page itself as the
                # answer would be stored as that script by the browser (audit S-9).
                return JSONResponse({"error": "not_found"}, status_code=404, headers={"Cache-Control": "no-store"})
            return FileResponse(index, headers={"Cache-Control": "no-cache"})
    return app


async def _maintenance(c: Ctx) -> None:
    """Daily automatic backup (with secrets, local volume only), retention purge, weather refresh."""
    last_backup = c.db.get_setting("last_auto_backup", 0) or 0
    tried_backup = last_weather = None  # monotonic; it starts near zero with the host, so 0 is no "long ago"
    while True:
        await asyncio.sleep(60)
        try:
            if now() - last_backup >= 86400 and (tried_backup is None or time.monotonic() - tried_backup >= BACKUP_RETRY_S):
                tried_backup = time.monotonic()
                # Off the event loop: a large database must not stall MQTT, REST polling and STOP commands (B-12).
                await asyncio.to_thread(backup.create, c.db, c.settings.data_dir, True, "auto")
                await asyncio.to_thread(backup.prune, c.settings.data_dir, c.settings.backup_keep)
                last_backup = now()
                c.db.set_setting("last_auto_backup", last_backup)
                days = int(c.db.get_setting("retention_days", 0) or 0)
                if days > 0:
                    cutoff = now() - days * 86400
                    c.db.x("DELETE FROM events WHERE COALESCE(utc, received_at) < ?", (cutoff,))
                    c.db.x("DELETE FROM runs WHERE ended_utc < ?", (cutoff,))
                    c.db.x("DELETE FROM notifications WHERE created_at < ?", (cutoff,))
                    c.db.x("DELETE FROM commands WHERE created_at < ?", (cutoff,))
        except Exception:
            log.exception("daily backup or cleanup failed, next try in %.0f min", BACKUP_RETRY_S / 60)
        try:
            if weather.config(c.db)["enabled"] and (
                    last_weather is None or time.monotonic() - last_weather >= weather.REFRESH_S):
                last_weather = time.monotonic()
                try:
                    await weather.fetch(c.db, c.weather_transport)
                except Exception as e:  # noqa: BLE001
                    log.warning("weather refresh failed: %s", type(e).__name__)
        except Exception:
            log.exception("maintenance failed")


def configure_logging(level: str) -> None:
    logging.basicConfig(level=level.upper(), format="%(asctime)s %(levelname)s %(name)s: %(message)s")
    # httpx logs every request with its full URL at INFO: webhook addresses usually contain a secret (audit S-6).
    for name in ("httpx", "httpcore"):
        logging.getLogger(name).setLevel(logging.WARNING)


def main() -> None:
    import uvicorn

    s = Settings.from_env()
    configure_logging(s.log_level)
    app = create_app(s)
    uvicorn.run(app, host=os.environ.get("GC_HTTP_HOST", "127.0.0.1"), port=int(os.environ.get("GC_HTTP_PORT", "8088")),
                proxy_headers=True, forwarded_allow_ips=os.environ.get("GC_FORWARDED_ALLOW_IPS", "127.0.0.1"),
                log_level=s.log_level, ws="websockets")
