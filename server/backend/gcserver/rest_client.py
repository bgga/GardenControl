"""Client of a controller's REST API v1 (docs/API.md) authenticated with an API token (docs/PROTOCOL.md)."""
from __future__ import annotations

import ipaddress
from dataclasses import dataclass
from typing import Any
from urllib.parse import urlsplit

import httpx

TIMEOUT = httpx.Timeout(connect=3.0, read=8.0, write=5.0, pool=3.0)


class DeviceUnreachable(Exception):
    """The request was not delivered (connection refused/DNS/connect timeout)."""


class DeviceNoAnswer(Exception):
    """The request may have been delivered but no answer arrived (read timeout, reset)."""


@dataclass
class Reply:
    status: int
    body: dict

    @property
    def ok(self) -> bool:
        return 200 <= self.status < 300

    @property
    def error(self) -> str:
        return str(self.body.get("error", "")) if isinstance(self.body, dict) else ""


def validate_rest_url(url: str) -> str | None:
    """Accept http(s)://host[:port] with a host the controller's Host policy allows (docs/API.md)."""
    if not url:
        return None
    try:
        u = urlsplit(url)
    except ValueError:
        return "invalid_url"
    if u.scheme not in ("http", "https") or not u.hostname or u.path not in ("", "/") or u.query or u.fragment:
        return "invalid_url"
    if u.username or u.password:
        return "invalid_url"
    host = u.hostname.lower()
    try:
        ipaddress.ip_address(host)
        return None
    except ValueError:
        pass
    if host == "localhost" or "." not in host:
        return None
    if any(host.endswith(s) for s in (".local", ".lan", ".home", ".home.arpa", ".internal", ".localdomain")):
        return None
    return "host_not_allowed_by_controller"


class DeviceRest:
    def __init__(self, base_url: str, token: str, transport: httpx.AsyncBaseTransport | None = None):
        self.base = base_url.rstrip("/") + "/api/v1/"
        self.token = token
        self.client = httpx.AsyncClient(timeout=TIMEOUT, transport=transport, follow_redirects=False,
                                        headers={"Accept": "application/json"})

    async def close(self) -> None:
        await self.client.aclose()

    async def call(self, method: str, path: str, body: Any = None, auth: bool = True) -> Reply:
        headers = {}
        if auth:
            headers["Authorization"] = "Bearer " + self.token
        content = None
        if body is not None:
            import json

            content = json.dumps(body, separators=(",", ":")).encode()
            headers["Content-Type"] = "application/json"
        try:
            r = await self.client.request(method, self.base + path, content=content, headers=headers)
        except (httpx.ConnectError, httpx.ConnectTimeout, httpx.UnsupportedProtocol, httpx.InvalidURL) as e:
            raise DeviceUnreachable(type(e).__name__) from e
        except httpx.HTTPError as e:
            raise DeviceNoAnswer(type(e).__name__) from e
        try:
            data = r.json() if r.content else {}
        except ValueError:
            data = {}
        if not isinstance(data, dict):
            data = {}
        return Reply(r.status_code, data)

    async def upload(self, path: str, data: bytes, sha256: str, limits: httpx.Timeout) -> Reply:
        """Firmware image (application/octet-stream) with its SHA-256 for the controller to check."""
        headers = {"Authorization": "Bearer " + self.token, "Content-Type": "application/octet-stream",
                   "X-Image-SHA256": sha256}
        try:
            r = await self.client.request("POST", self.base + path, content=data, headers=headers, timeout=limits)
        except (httpx.ConnectError, httpx.ConnectTimeout, httpx.UnsupportedProtocol, httpx.InvalidURL) as e:
            raise DeviceUnreachable(type(e).__name__) from e
        except httpx.HTTPError as e:
            raise DeviceNoAnswer(type(e).__name__) from e
        try:
            body = r.json() if r.content else {}
        except ValueError:
            body = {}
        return Reply(r.status_code, body if isinstance(body, dict) else {})

    async def get(self, path: str, auth: bool = True) -> Reply:
        return await self.call("GET", path, auth=auth)
