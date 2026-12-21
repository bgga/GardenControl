"""Runtime settings from environment variables (12-factor; docs/SERVER.md lists every variable)."""
from __future__ import annotations

import os
import re
from dataclasses import dataclass, field
from pathlib import Path


def _env(name: str, default: str = "") -> str:
    """Value of NAME, or the contents of the file named by NAME_FILE (Docker secrets)."""
    path = os.environ.get(name + "_FILE")
    if path:
        try:
            return Path(path).read_text(encoding="utf-8").strip()
        except OSError as e:
            # Typical cause: Compose (without Swarm) mounts file secrets with the host owner and mode, and the
            # server runs as uid 10001 (docs/SERVER.md ch. 2). Fail with a clear message, not a traceback.
            raise SystemExit(f"cannot read {name}_FILE={path}: {e.strerror} "
                             f"(the server runs as uid {os.getuid()}; see docs/SERVER.md)") from None
    return os.environ.get(name, default)


def _bool(name: str, default: bool) -> bool:
    v = _env(name, "")
    if not v:
        return default
    return v.strip().lower() in ("1", "true", "yes", "on")


_TOPIC_RE = re.compile(r"^[A-Za-z0-9_-]{1,64}$")


@dataclass
class Settings:
    data_dir: Path = Path("server-data")
    static_dir: Path | None = None
    mqtt_enabled: bool = False
    mqtt_host: str = "127.0.0.1"
    mqtt_port: int = 1883
    mqtt_username: str = ""
    mqtt_password: str = ""
    mqtt_client_id: str = ""
    base_topics: list[str] = field(default_factory=lambda: ["gardencontrol"])
    secure_cookies: bool = False
    session_idle_s: int = 24 * 3600
    session_absolute_s: int = 30 * 24 * 3600
    # REST fallback polling of devices when MQTT is unavailable for them.
    rest_poll_s: float = 5.0
    sync_period_s: float = 300.0
    command_timeout_s: float = 5.0
    # Hosts allowed in the Host header (empty = any; behind Traefik set the public host name).
    allowed_hosts: list[str] = field(default_factory=list)
    log_level: str = "info"
    backup_keep: int = 7
    # Without an answer for this long the REST channel counts as down (docs/PROTOCOL.md section 10).
    rest_offline_s: float = 15.0
    # GitHub repository whose releases supply firmware images for OTA (owner/name, ADR-034).
    releases_repo: str = "bgga/GardenControl"

    def host_allowed(self, host_header: str) -> bool:
        """GC_ALLOWED_HOSTS check against DNS rebinding (HTTP and WebSocket). Loopback literals stay allowed
        (container health check, SSH tunnel); a DNS-rebinding page never sends them."""
        host = host_header.rsplit(":", 1)[0].lower().strip("[]")
        return not self.allowed_hosts or host in self.allowed_hosts or host in ("127.0.0.1", "::1", "localhost")

    @staticmethod
    def from_env() -> "Settings":
        s = Settings()
        s.data_dir = Path(_env("GC_DATA_DIR", "server-data"))
        sd = _env("GC_STATIC_DIR", "")
        s.static_dir = Path(sd) if sd else None
        s.mqtt_host = _env("GC_MQTT_HOST", "")
        s.mqtt_enabled = bool(s.mqtt_host) and _bool("GC_MQTT_ENABLED", True)
        s.mqtt_port = int(_env("GC_MQTT_PORT", "1883"))
        s.mqtt_username = _env("GC_MQTT_USERNAME", "")
        s.mqtt_password = _env("GC_MQTT_PASSWORD", "")
        s.mqtt_client_id = _env("GC_MQTT_CLIENT_ID", "")
        topics = [t.strip() for t in _env("GC_MQTT_BASE_TOPICS", "gardencontrol").split(",") if t.strip()]
        for t in topics:
            if not _TOPIC_RE.match(t):
                raise ValueError(f"invalid base topic: {t!r}")
        s.base_topics = topics or ["gardencontrol"]
        s.secure_cookies = _bool("GC_SECURE_COOKIES", False)
        s.rest_poll_s = float(_env("GC_REST_POLL_S", "5"))
        s.sync_period_s = float(_env("GC_SYNC_PERIOD_S", "300"))
        s.allowed_hosts = [h.strip().lower() for h in _env("GC_ALLOWED_HOSTS", "").split(",") if h.strip()]
        s.log_level = _env("GC_LOG_LEVEL", "info")
        s.backup_keep = int(_env("GC_BACKUP_KEEP", "7"))
        s.releases_repo = _env("GC_RELEASES_REPO", "bgga/GardenControl")
        if not re.match(r"^[A-Za-z0-9_.-]{1,100}/[A-Za-z0-9_.-]{1,100}$", s.releases_repo):
            raise ValueError(f"invalid GC_RELEASES_REPO: {s.releases_repo!r}")
        return s
