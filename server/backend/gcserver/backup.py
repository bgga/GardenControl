"""Backups of the server database. Downloads exclude secrets (device API tokens, sessions) unless explicitly
requested. Restore is staged and applied at the next start (the live database is never swapped underneath
running tasks)."""
from __future__ import annotations

import json
import shutil
import sqlite3
import time
from pathlib import Path

from .db import SCHEMA_VERSION, Database

MAGIC = b"SQLite format 3\x00"
REQUIRED_TABLES = {"settings", "users", "devices", "events", "runs", "alarms"}


def backups_dir(data_dir: Path) -> Path:
    d = data_dir / "backups"
    d.mkdir(parents=True, exist_ok=True)
    try:
        d.chmod(0o700)
    except OSError:
        pass
    return d


def create(db: Database, data_dir: Path, include_secrets: bool, label: str = "manual") -> Path:
    stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime())
    target = backups_dir(data_dir) / f"gcserver-{stamp}-{label}{'' if include_secrets else '-nosecrets'}.sqlite"
    db.backup_to(target)
    target.chmod(0o600)
    if not include_secrets:
        c = sqlite3.connect(str(target))
        try:
            c.execute("UPDATE devices SET api_token=''")
            c.execute("DELETE FROM sessions")
            # The webhook URL usually embeds a secret (HA webhook id, ntfy topic, Gotify token) - audit B-3.
            row = c.execute("SELECT value FROM settings WHERE key='notifications'").fetchone()
            if row:
                n = json.loads(row[0])
                if isinstance(n, dict) and n.get("webhook_url"):
                    n["webhook_url"] = ""
                    c.execute("UPDATE settings SET value=? WHERE key='notifications'", (json.dumps(n),))
            c.commit()
            c.execute("VACUUM")
        finally:
            c.close()
    return target


def prune(data_dir: Path, keep: int) -> None:
    files = sorted(backups_dir(data_dir).glob("gcserver-*-auto.sqlite"))
    for f in files[:-keep] if keep > 0 else []:
        f.unlink(missing_ok=True)


def validate(path: Path) -> str | None:
    with open(path, "rb") as f:
        if f.read(16) != MAGIC:
            return "not_sqlite"
    try:
        c = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
        try:
            ver = c.execute("PRAGMA user_version").fetchone()[0]
            tables = {r[0] for r in c.execute("SELECT name FROM sqlite_master WHERE type='table'")}
            ok = c.execute("PRAGMA integrity_check").fetchone()[0]
        finally:
            c.close()
    except sqlite3.DatabaseError:
        return "corrupt"
    if ok != "ok":
        return "integrity_check_failed"
    if ver < 1 or ver > SCHEMA_VERSION:
        return "unsupported_schema"
    if not REQUIRED_TABLES <= tables:
        return "missing_tables"
    return None


def stage_restore(upload: Path, data_dir: Path) -> str | None:
    err = validate(upload)
    if err:
        upload.unlink(missing_ok=True)
        return err
    shutil.move(str(upload), str(data_dir / "restore-pending.sqlite"))
    return None


def apply_pending(data_dir: Path, db_path: Path) -> bool:
    """Called before the database is opened."""
    pending = data_dir / "restore-pending.sqlite"
    if not pending.exists():
        return False
    if validate(pending):
        pending.rename(data_dir / f"restore-rejected-{int(time.time())}.sqlite")
        return False
    if db_path.exists():
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime())
        shutil.move(str(db_path), str(backups_dir(data_dir) / f"gcserver-{stamp}-pre-restore.sqlite"))
        for ext in ("-wal", "-shm"):
            Path(str(db_path) + ext).unlink(missing_ok=True)
    shutil.move(str(pending), str(db_path))
    return True
