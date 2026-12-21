"""Backups of the server database. Downloads exclude secrets (device API tokens, sessions) unless explicitly
requested. Restore is staged and applied at the next start (the live database is never swapped underneath
running tasks)."""
from __future__ import annotations

import json
import logging
import shutil
import sqlite3
import time
from pathlib import Path

from .db import SCHEMA_VERSION, Database

log = logging.getLogger("gcserver.backup")
MAGIC = b"SQLite format 3\x00"
PART = ".part"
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
    # Written under another name and renamed when it is complete: a copy cut short by a full disk must never look like a
    # backup, let alone push a good one out of the rotation (audit S-13).
    part = target.with_name(target.name + PART)
    try:
        _write(db, part, include_secrets)
        err = validate(part)
        if err:
            raise OSError(f"backup not usable: {err}")
        part.replace(target)
    except BaseException:
        part.unlink(missing_ok=True)
        raise
    return target


def _write(db: Database, target: Path, include_secrets: bool) -> None:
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


def prune(data_dir: Path, keep: int) -> None:
    """Keeps the newest `keep` automatic copies that can be restored. Copies that are no database at all go away."""
    d = backups_dir(data_dir)
    for f in d.glob(f"gcserver-*{PART}*"):  # left by a killed process
        if time.time() - f.stat().st_mtime > 3600:
            f.unlink(missing_ok=True)
    good = []
    for f in sorted(d.glob("gcserver-*-auto.sqlite")):
        err = validate(f)
        if err in ("not_sqlite", "corrupt"):
            log.warning("removing an unusable automatic backup %s (%s)", f.name, err)
            f.unlink(missing_ok=True)
        elif err is None:
            good.append(f)
    for f in good[:-keep] if keep > 0 else []:
        f.unlink(missing_ok=True)


def validate(path: Path) -> str | None:
    with open(path, "rb") as f:
        if f.read(16) != MAGIC:
            return "not_sqlite"
    try:
        # immutable: nobody writes to a finished copy, and without it SQLite leaves -wal and -shm files beside it.
        c = sqlite3.connect(f"file:{path}?mode=ro&immutable=1", uri=True)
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
        copy = backups_dir(data_dir) / f"gcserver-{stamp}-pre-restore.sqlite"
        # After a sudden power loss the last writes are only in the WAL file: bring them into the copy.
        try:
            con = sqlite3.connect(str(db_path), timeout=10)
            try:
                con.execute("PRAGMA wal_checkpoint(TRUNCATE)")
            finally:
                con.close()
        except sqlite3.DatabaseError as e:
            log.warning("database before the restore not readable (%s), kept as it is", e)
        shutil.move(str(db_path), str(copy))
        wal = Path(str(db_path) + "-wal")
        if wal.exists() and wal.stat().st_size:
            shutil.move(str(wal), str(copy) + "-wal")
        for ext in ("-wal", "-shm"):
            Path(str(db_path) + ext).unlink(missing_ok=True)
    shutil.move(str(pending), str(db_path))
    return True
