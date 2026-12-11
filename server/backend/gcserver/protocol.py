"""GardenControl Link protocol (docs/PROTOCOL.md): topics, identifiers, command payloads."""
from __future__ import annotations

import json
import os
import re
import time
from dataclasses import dataclass
from typing import Any

SUPPORTED_PROTO = 1
DEVICE_ID_RE = re.compile(r"^gc-[0-9a-z]{2,16}$")
REQUEST_ID_RE = re.compile(r"^[A-Za-z0-9_-]{1,40}$")
MAX_PAYLOAD = 16 * 1024  # inbound MQTT payload bound (discovery-sized messages are not subscribed)
CMD_PAYLOAD_MAX = 256    # controller limit for cmd/# payloads

# Topic suffixes the server subscribes to under <base>/<device_id>/
SUBSCRIPTIONS = ("meta", "availability", "state", "zone/+/state", "program/+/state", "event", "cmd_result")

_CROCKFORD = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"


def new_request_id() -> str:
    """'s' + ULID (48-bit ms timestamp + 80 random bits, Crockford base32): unique and time ordered."""
    t = int(time.time() * 1000) & ((1 << 48) - 1)
    r = int.from_bytes(os.urandom(10), "big")
    v = (t << 80) | r
    chars = []
    for _ in range(26):
        chars.append(_CROCKFORD[v & 31])
        v >>= 5
    return "s" + "".join(reversed(chars))


@dataclass
class Topic:
    base: str
    device_id: str
    kind: str          # meta | availability | state | zone_state | program_state | event | cmd_result
    object_id: int = 0


def parse_topic(topic: str, bases: list[str]) -> Topic | None:
    for base in bases:
        prefix = base + "/"
        if not topic.startswith(prefix):
            continue
        rest = topic[len(prefix):].split("/")
        if not rest or not DEVICE_ID_RE.match(rest[0]):
            return None
        dev, tail = rest[0], rest[1:]
        if tail in (["meta"], ["availability"], ["state"], ["event"], ["cmd_result"]):
            return Topic(base, dev, tail[0])
        if len(tail) == 3 and tail[0] in ("zone", "program") and tail[2] == "state" and tail[1].isdigit():
            oid = int(tail[1])
            if 1 <= oid <= 999:
                return Topic(base, dev, tail[0] + "_state", oid)
        return None
    return None


def parse_json_object(payload: bytes) -> dict | None:
    if len(payload) > MAX_PAYLOAD:
        return None
    try:
        v = json.loads(payload.decode("utf-8"))
    except (UnicodeDecodeError, ValueError):
        return None
    return v if isinstance(v, dict) else None


# ---- commands -----------------------------------------------------------------------------------------------

# Commands the server may request. There is deliberately no relay/output command (docs/PROTOCOL.md).
COMMANDS = {
    # name: (needs object id, mqtt sub-topic template or None, start-like (needs ts, never retried))
    "stop": (False, "stop", False),
    "arm": (False, "mode", True),
    "disarm": (False, "mode", False),
    "ack_all": (False, "alarms/ack_all", False),
    "ack": (True, None, False),
    "zone_start": (True, "zone/{id}/start", True),
    "zone_stop": (True, "zone/{id}/stop", False),
    "zone_duration": (True, "zone/{id}/duration", False),
    "program_start": (True, "program/{id}/start", True),
    "program_stop": (True, "program/{id}/stop", False),
}
MODES = ("auto", "manual", "service")


@dataclass
class CommandSpec:
    name: str
    object_id: int = 0
    duration_s: int = 0
    mode: str = ""

    def validate(self) -> str | None:
        if self.name not in COMMANDS:
            return "unknown_command"
        needs_id = COMMANDS[self.name][0]
        if needs_id and not (1 <= self.object_id <= 999):
            return "bad_object_id"
        if self.name == "arm" and self.mode not in MODES:
            return "invalid_mode"
        if self.name == "zone_duration" and not (1 <= self.duration_s <= 86400):
            return "invalid_duration"
        if self.name == "zone_start" and self.duration_s and not (1 <= self.duration_s <= 86400):
            return "invalid_duration"
        return None

    @property
    def start_like(self) -> bool:
        return COMMANDS[self.name][2]

    def mqtt_topic_suffix(self) -> str | None:
        t = COMMANDS[self.name][1]
        return t.format(id=self.object_id) if t else None

    def mqtt_payload(self, request_id: str, proto: int, ts: int | None = None) -> bytes:
        """JSON envelope; protocol 0 controllers only understand the plain-text disarm for `mode`."""
        if self.name == "disarm" and proto < 1:
            return b"disarmed"
        body: dict[str, Any] = {"request_id": request_id}
        if self.start_like or self.name == "ack_all":
            body["ts"] = int(ts if ts is not None else time.time())
        if self.name == "arm":
            body["mode"] = self.mode
        if self.name == "disarm":
            body["mode"] = "disarmed"
        if self.name in ("zone_start", "zone_duration") and self.duration_s:
            body["duration_s"] = self.duration_s
        raw = json.dumps(body, separators=(",", ":")).encode()
        if len(raw) > CMD_PAYLOAD_MAX:  # explicit: must hold even under python -O
            raise ValueError("command payload too large")
        return raw

    def rest_call(self, request_id: str) -> tuple[str, str, dict]:
        """(method, path under /api/v1/, body)."""
        i = self.object_id
        if self.name == "stop":
            return "POST", "stop", {}
        if self.name == "arm":
            return "POST", "arm", {"mode": self.mode}
        if self.name == "disarm":
            return "POST", "disarm", {}
        if self.name == "ack_all":
            return "POST", "alarms/ack_all", {}
        if self.name == "ack":
            return "POST", f"alarms/{i}/ack", {}
        if self.name == "zone_start":
            b: dict[str, Any] = {"request_id": request_id}
            if self.duration_s:
                b["duration_s"] = self.duration_s
            return "POST", f"zones/{i}/start", b
        if self.name == "zone_stop":
            return "POST", f"zones/{i}/stop", {}
        if self.name == "zone_duration":
            return "POST", f"zones/{i}/duration", {"duration_s": self.duration_s}
        if self.name == "program_start":
            return "POST", f"programs/{i}/start", {"request_id": request_id}
        if self.name == "program_stop":
            return "POST", f"programs/{i}/stop", {}
        raise ValueError(self.name)
