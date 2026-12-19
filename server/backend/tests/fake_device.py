"""In-process stand-in for a controller's REST API v1 (subset used by the server), for deterministic unit tests.
Integration tests use the real simulator (tests/integration/test_server_sim.py)."""
from __future__ import annotations

import json
import re
from urllib.parse import parse_qs, urlsplit

import httpx

TOKEN = "gct_" + "a" * 64


def base_config() -> dict:
    return {
        "schema_version": 1, "revision": 0, "device_name": "Fake", "language": "pl", "adjust_pct": 100,
        "time": {"tz_name": "Europe/Warsaw", "tz_posix": "CET-1CEST,M3.5.0,M10.5.0/3", "sntp_enabled": True,
                 "sntp_server": "pool.ntp.org"},
        "limits": {"zone_max_s": 1800, "cycle_max_s": 7200, "gap_s": 2, "service_max_s": 300},
        "master": {"enabled": False, "output": {"driver": "local", "channel": 8}, "lead_s": 1, "lag_s": 1},
        "zones": [{"id": 1, "name": "Front", "type": "sprinkler", "output": {"driver": "local", "channel": 1},
                   "enabled": True, "default_s": 60, "max_s": 600},
                  {"id": 2, "name": "Back", "type": "drip", "output": {"driver": "local", "channel": 2},
                   "enabled": True, "default_s": 60, "max_s": 600}],
        "programs": [{"id": 1, "name": "Morning", "enabled": True, "weekdays": [1, 3, 5], "start_times": ["06:00"],
                      "steps": [{"zone_id": 1, "duration_s": 300}, {"zone_id": 2, "duration_s": 120}]}],
        "inputs": [], "mqtt": {"enabled": False}, "network": {"hostname": "fake", "dhcp": True},
    }


class FakeDevice:
    def __init__(self, device_id: str = "gc-fake01", token: str = TOKEN):
        self.device_id = device_id
        self.token = token
        self.boot_id = "00000000000000aa"
        self.revision = 0
        self.config = base_config()
        self.events: list[dict] = []
        self.mode = "disarmed"
        self.current: dict | None = None
        self.alarms: list[dict] = []
        self.next_runs: list[dict] = []
        self.reachable = True
        self.busy = False
        self.requests: list[tuple[str, str, dict | None]] = []
        self.dedupe: dict[str, dict] = {}
        self.seq = 0
        self.caps = ["cmd_json", "event_stream", "api_tokens"]
        self.firmware_token = False  # token created with the firmware permission
        self.ota_images: list[tuple[bytes, str]] = []
        self.fw_version = "0.3.0-dev"
        self.hw_status = "UNVERIFIED_HARDWARE"
        self.hil_report = ""
        self.sensors: list[dict] | None = None  # firmware from 0.6.0-rc.3

    # -- helpers for tests --
    def add_event(self, type_: str, utc: int, **kw) -> dict:
        self.seq += 1
        e = {"seq": self.seq, "utc": utc, "mono_ms": self.seq * 1000, "type": type_, "origin": kw.pop("origin", "web"),
             "code": kw.pop("code", ""), "detail": "", **kw}
        self.events.append(e)
        return e

    def transport(self) -> httpx.MockTransport:
        return httpx.MockTransport(self.handle)

    def handle(self, req: httpx.Request) -> httpx.Response:
        if not self.reachable:
            raise httpx.ConnectError("unreachable", request=req)
        u = urlsplit(str(req.url))
        path = u.path.removeprefix("/api/v1/")
        if path == "ota":
            return self.ota(req)
        body = json.loads(req.content) if req.content else None
        self.requests.append((req.method, path, body))
        if path == "info":
            return self._j({"device": {"id": self.device_id, "fw_version": self.fw_version, "simulated": True},
                            "proto": 1, "boot_id": self.boot_id, "api": "v1", "caps": self.caps})
        if req.headers.get("authorization") != "Bearer " + self.token:
            return self._j({"error": "unauthorized"}, 401)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        if req.method == "GET" and path == "status":
            return self._j(self.status())
        if req.method == "GET" and path == "config":
            return self._j({"revision": self.revision, "config": self.config,
                            "inventory": {"outputs": [{"id": "local", "channels": 8, "simulated": True, "remote": False}],
                                          "inputs": 8},
                            "hard_limits": {"hard_zone_max_s": 7200}, "secrets": {"mqtt_password_set": False}})
        if req.method == "PUT" and path == "config":
            if self.busy:
                return self._j({"error": "busy"}, 409)
            if body["expected_revision"] != self.revision:
                return self._j({"error": "revision_conflict"}, 409)
            if not body["config"].get("zones") and body["config"].get("programs"):
                return self._j({"error": "invalid_config", "fields": [{"path": "programs[0]", "code": "unknown_ref"}]}, 422)
            self.revision += 1
            self.config = dict(body["config"], revision=self.revision)
            return self._j({"ok": True, "revision": self.revision, "persisted": True})
        if req.method == "GET" and path == "history":
            since = int(q.get("since", 0))
            limit = int(q.get("limit", 100))
            ev = [e for e in self.events if e["seq"] > since][:limit]
            return self._j({"last_seq": self.seq, "capacity": 512, "persistent": True, "events": ev})
        if req.method == "POST":
            return self.command(path, body or {})
        return self._j({"error": "not_found"}, 404)

    def command(self, path: str, body: dict) -> httpx.Response:
        if path == "stop":
            self.current = None
            self.mode = "disarmed"
            return self._j({"ok": True, "latency_ms": 1})
        if path == "arm":
            self.mode = body["mode"]
            return self._j({"ok": True})
        if path == "disarm":
            self.mode = "disarmed"
            return self._j({"ok": True})
        m = re.match(r"^zones/(\d+)/start$", path)
        if m:
            rid = body.get("request_id", "")
            if rid in self.dedupe:
                return self._j({**self.dedupe[rid], "duplicate": True})
            if self.mode not in ("manual", "service"):
                return self._j({"error": "disarmed"}, 409)
            self.current = {"zone_id": int(m.group(1)), "program_id": 0, "remaining_s": body.get("duration_s", 60)}
            self.dedupe[rid] = {"ok": True, "value": 0}
            return self._j({"ok": True, "value": 0, "duplicate": False})
        if re.match(r"^alarms/(\d+)/ack$", path) or path == "alarms/ack_all":
            for a in self.alarms:
                a["acked"] = True
            return self._j({"ok": True})
        return self._j({"ok": True})

    def ota(self, req: httpx.Request) -> httpx.Response:
        """Mimics POST /api/v1/ota of firmware >= 0.4.0 (session/permission, disarmed, kind marker, SHA-256)."""
        import hashlib

        self.requests.append((req.method, "ota", None))
        if "ota_v1" not in self.caps:
            return self._j({"error": "not_found"}, 404)
        if req.headers.get("authorization") != "Bearer " + self.token:
            return self._j({"error": "unauthorized"}, 401)
        if not self.firmware_token:
            return self._j({"error": "session_required"}, 403)
        if self.mode != "disarmed" or self.current:
            return self._j({"error": "must_disarm"}, 409)
        data = req.content
        if hashlib.sha256(data).hexdigest() != req.headers.get("x-image-sha256"):
            return self._j({"error": "ota_sha256_mismatch"}, 422)
        if b"GC-IMAGE-KIND:" + b"controller;" not in data:
            return self._j({"error": "ota_not_gardencontrol"}, 422)
        self.ota_images.append((data, req.headers.get("x-image-sha256", "")))
        return self._j({"ok": True, "version": "9.9.9", "bytes": len(data), "restarting": True})

    def status(self) -> dict:
        dev = {"id": self.device_id, "fw_version": self.fw_version, "simulated": True, "hw_status": self.hw_status}
        if self.hil_report:
            dev["hil_report"] = self.hil_report
        return {"device": dev, "mode": self.mode,
                "armed": self.mode not in ("disarmed", "fault"),
                "phase": "watering" if self.current else "idle", "revision": self.revision, "boot_id": self.boot_id,
                "uptime_s": 10, "time": {"valid": True}, "current": self.current, "queue": [],
                "outputs": [{"ref": "local:1", "role": "zone", "zone_id": 1,
                             "state": "on" if self.current and self.current["zone_id"] == 1 else "off"}],
                "alarms": self.alarms, "rain": {"configured": False, "active": False},
                "next_runs": self.next_runs, **({"sensors": self.sensors} if self.sensors is not None else {})}

    @staticmethod
    def _j(obj: dict, status: int = 200) -> httpx.Response:
        return httpx.Response(status, json=obj)
