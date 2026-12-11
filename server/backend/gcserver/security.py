"""Passwords (scrypt), session tokens, CSRF tokens, first-run setup code and login backoff."""
from __future__ import annotations

import hashlib
import hmac
import os
import secrets
import time

SCRYPT_N, SCRYPT_R, SCRYPT_P = 2**14, 8, 1
PW_MIN, PW_MAX = 10, 128
SETUP_WINDOW_S = 30 * 60
SETUP_MAX_ATTEMPTS = 5
_CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"


def password_ok(pw: str) -> bool:
    return isinstance(pw, str) and PW_MIN <= len(pw) <= PW_MAX and not any(ord(c) < 32 for c in pw)


def hash_password(pw: str) -> str:
    salt = os.urandom(16)
    h = hashlib.scrypt(pw.encode("utf-8"), salt=salt, n=SCRYPT_N, r=SCRYPT_R, p=SCRYPT_P, dklen=32)
    return f"scrypt${SCRYPT_N}${SCRYPT_R}${SCRYPT_P}${salt.hex()}${h.hex()}"


_DUMMY_HASH: str | None = None


def dummy_password_check(pw: str) -> bool:
    """Same scrypt cost as a real check, for unknown user names: login latency must not reveal which names exist
    (audit B-5). Always False."""
    global _DUMMY_HASH
    if _DUMMY_HASH is None:
        _DUMMY_HASH = hash_password(os.urandom(16).hex())
    verify_password(pw, _DUMMY_HASH)
    return False


def verify_password(pw: str, stored: str) -> bool:
    try:
        kind, n, r, p, salt, h = stored.split("$")
        if kind != "scrypt":
            return False
        calc = hashlib.scrypt(pw.encode("utf-8"), salt=bytes.fromhex(salt), n=int(n), r=int(r), p=int(p),
                              dklen=len(h) // 2)
        return hmac.compare_digest(calc.hex(), h)
    except (ValueError, TypeError):
        return False


def new_token() -> str:
    return secrets.token_urlsafe(32)


def token_hash(token: str) -> str:
    return hashlib.sha256(token.encode("utf-8")).hexdigest()


def new_setup_code() -> str:
    raw = "".join(secrets.choice(_CODE_ALPHABET) for _ in range(10))
    return raw[:5] + "-" + raw[5:]


class SetupCode:
    """One-time code printed to the server log while no user exists (same idea as the controller, ADR-007)."""

    def __init__(self) -> None:
        self.code = new_setup_code()
        self.created = time.monotonic()
        self.attempts = 0

    def active(self) -> bool:
        return time.monotonic() - self.created < SETUP_WINDOW_S and self.attempts < SETUP_MAX_ATTEMPTS

    def check(self, code: str) -> bool:
        if not self.active():
            return False
        self.attempts += 1
        norm = code.replace("-", "").replace(" ", "").upper()
        return hmac.compare_digest(norm, self.code.replace("-", ""))


class LoginThrottle:
    """Exponential backoff per client address and per existing user name (in memory). Unknown user names get no
    entry of their own, so a spray of junk names cannot grow the table; when the address entries exceed MAX_KEYS,
    only entries that are not blocking right now are dropped, and user entries never (audit B-4)."""

    FREE = 5
    MAX_S = 300
    MAX_KEYS = 10000

    def __init__(self) -> None:
        self._fail: dict[str, tuple[int, float]] = {}

    def retry_after(self, *keys: str) -> int:
        now = time.monotonic()
        worst = 0.0
        for k in keys:
            n, until = self._fail.get(k, (0, 0.0))
            worst = max(worst, until - now)
        return int(worst + 0.999) if worst > 0 else 0

    def failed(self, *keys: str) -> None:
        now = time.monotonic()
        for k in keys:
            n, _ = self._fail.get(k, (0, 0.0))
            n += 1
            delay = 0.0 if n < self.FREE else min(2 ** (n - self.FREE), self.MAX_S)
            self._fail[k] = (n, now + delay)
        if len(self._fail) > self.MAX_KEYS:  # bound memory under an address spray
            for k in [k for k, (_, until) in self._fail.items() if until <= now and not k.startswith("user:")]:
                del self._fail[k]

    def ok(self, *keys: str) -> None:
        for k in keys:
            self._fail.pop(k, None)
