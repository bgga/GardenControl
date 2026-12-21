"""SQLite storage (stdlib sqlite3, WAL). Queries are short and run synchronously under one lock: the server
manages a handful of controllers, so blocking the event loop for sub-millisecond statements is acceptable and
keeps ordering deterministic. Schema changes are numbered migrations tracked in PRAGMA user_version."""
from __future__ import annotations

import json
import sqlite3
import threading
import time
from contextlib import contextmanager
from pathlib import Path
from typing import Any, Iterable, Iterator

SCHEMA_VERSION = 4

MIGRATIONS: dict[int, str] = {
    1: """
CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE users (
  id INTEGER PRIMARY KEY,
  username TEXT NOT NULL UNIQUE COLLATE NOCASE,
  pw_hash TEXT NOT NULL,
  role TEXT NOT NULL CHECK (role IN ('admin','operator','viewer')),
  language TEXT NOT NULL DEFAULT 'pl',
  disabled INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);
CREATE TABLE sessions (
  token_hash TEXT PRIMARY KEY,
  user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  csrf TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  last_seen INTEGER NOT NULL
);
CREATE TABLE devices (
  device_id TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  base_topic TEXT NOT NULL DEFAULT '',
  rest_url TEXT NOT NULL DEFAULT '',
  api_token TEXT NOT NULL DEFAULT '',
  adopted INTEGER NOT NULL DEFAULT 0,
  proto INTEGER NOT NULL DEFAULT 0,
  simulated INTEGER NOT NULL DEFAULT 0,
  fw_version TEXT NOT NULL DEFAULT '',
  boot_id TEXT NOT NULL DEFAULT '',
  first_seen INTEGER NOT NULL,
  last_seen INTEGER,
  synced_seq INTEGER NOT NULL DEFAULT 0,
  history_epoch INTEGER NOT NULL DEFAULT 0,
  reported_revision INTEGER,
  reported_config TEXT,
  reported_config_at INTEGER,
  reported_inventory TEXT
);
CREATE TABLE zone_meta (
  device_id TEXT NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,
  zone_id INTEGER NOT NULL,
  flow_lpm REAL,
  area_m2 REAL,
  color TEXT,
  map_points TEXT,
  PRIMARY KEY (device_id, zone_id)
);
CREATE TABLE config_drafts (
  device_id TEXT PRIMARY KEY REFERENCES devices(device_id) ON DELETE CASCADE,
  base_revision INTEGER NOT NULL,
  base_config TEXT NOT NULL,
  config TEXT NOT NULL,
  status TEXT NOT NULL,
  detail TEXT NOT NULL DEFAULT '',
  attempts INTEGER NOT NULL DEFAULT 0,
  last_attempt INTEGER,
  updated_at INTEGER NOT NULL,
  updated_by INTEGER
);
CREATE TABLE commands (
  request_id TEXT PRIMARY KEY,
  device_id TEXT NOT NULL,
  command TEXT NOT NULL,
  args TEXT NOT NULL DEFAULT '{}',
  channel TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL,
  result TEXT NOT NULL DEFAULT '',
  user_id INTEGER,
  created_at INTEGER NOT NULL,
  done_at INTEGER
);
CREATE INDEX commands_device ON commands(device_id, created_at);
CREATE TABLE events (
  device_id TEXT NOT NULL,
  epoch INTEGER NOT NULL DEFAULT 0,
  seq INTEGER NOT NULL,
  utc INTEGER,
  boot_id TEXT NOT NULL DEFAULT '',
  type TEXT NOT NULL,
  origin TEXT NOT NULL DEFAULT '',
  zone_id INTEGER,
  program_id INTEGER,
  value INTEGER,
  code TEXT NOT NULL DEFAULT '',
  detail TEXT NOT NULL DEFAULT '',
  received_at INTEGER NOT NULL,
  PRIMARY KEY (device_id, epoch, seq)
);
CREATE INDEX events_utc ON events(utc);
CREATE TABLE history_gaps (
  id INTEGER PRIMARY KEY,
  device_id TEXT NOT NULL,
  epoch INTEGER NOT NULL DEFAULT 0,
  after_seq INTEGER NOT NULL,
  before_seq INTEGER NOT NULL,
  reason TEXT NOT NULL DEFAULT 'seq_gap',
  detected_at INTEGER NOT NULL,
  UNIQUE (device_id, epoch, after_seq, before_seq)
);
CREATE TABLE runs (
  device_id TEXT NOT NULL,
  epoch INTEGER NOT NULL DEFAULT 0,
  stop_seq INTEGER NOT NULL,
  zone_id INTEGER NOT NULL,
  program_id INTEGER,
  origin TEXT NOT NULL DEFAULT '',
  started_utc INTEGER,
  ended_utc INTEGER,
  planned_s INTEGER,
  actual_s INTEGER NOT NULL,
  reason TEXT NOT NULL DEFAULT '',
  PRIMARY KEY (device_id, epoch, stop_seq)
);
CREATE INDEX runs_utc ON runs(ended_utc);
CREATE TABLE alarms (
  id INTEGER PRIMARY KEY,
  device_id TEXT NOT NULL DEFAULT '',
  source TEXT NOT NULL CHECK (source IN ('device','server')),
  code TEXT NOT NULL,
  severity TEXT NOT NULL,
  detail TEXT NOT NULL DEFAULT '',
  device_alarm_id INTEGER NOT NULL DEFAULT 0,
  active INTEGER NOT NULL,
  acked INTEGER NOT NULL DEFAULT 0,
  raised_at INTEGER NOT NULL,
  cleared_at INTEGER,
  UNIQUE (device_id, source, code, device_alarm_id)
);
CREATE TABLE notifications (
  id INTEGER PRIMARY KEY,
  created_at INTEGER NOT NULL,
  level TEXT NOT NULL,
  device_id TEXT NOT NULL DEFAULT '',
  code TEXT NOT NULL,
  detail TEXT NOT NULL DEFAULT '',
  read INTEGER NOT NULL DEFAULT 0,
  delivery TEXT NOT NULL DEFAULT ''
);
CREATE TABLE audit (
  id INTEGER PRIMARY KEY,
  at INTEGER NOT NULL,
  user_id INTEGER,
  username TEXT NOT NULL DEFAULT '',
  action TEXT NOT NULL,
  device_id TEXT NOT NULL DEFAULT '',
  detail TEXT NOT NULL DEFAULT ''
);
CREATE TABLE firmware_images (
  id INTEGER PRIMARY KEY,
  version TEXT NOT NULL,
  board TEXT NOT NULL DEFAULT '',
  sha256 TEXT NOT NULL UNIQUE,
  size INTEGER NOT NULL,
  filename TEXT NOT NULL,
  notes TEXT NOT NULL DEFAULT '',
  uploaded_at INTEGER NOT NULL,
  uploaded_by INTEGER
);
CREATE TABLE garden_map (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  image BLOB,
  image_type TEXT NOT NULL DEFAULT '',
  updated_at INTEGER NOT NULL
);
""",
    # 2 (0.4.0, ADR-034): firmware images from GitHub releases are verified against the release SHA256SUMS;
    # only verified controller images may be sent to controllers.
    2: """
ALTER TABLE firmware_images ADD COLUMN source TEXT NOT NULL DEFAULT 'upload';
ALTER TABLE firmware_images ADD COLUMN release_tag TEXT NOT NULL DEFAULT '';
ALTER TABLE firmware_images ADD COLUMN verified INTEGER NOT NULL DEFAULT 0;
ALTER TABLE firmware_images ADD COLUMN kind TEXT NOT NULL DEFAULT '';
""",
    # 3 (0.6.0, ADR-055): sensor readings, one row per minute and watering zone (0 = all zone valves closed).
    3: """
CREATE TABLE sensor_minutes (
  device_id TEXT NOT NULL,
  sensor_id INTEGER NOT NULL,
  ts INTEGER NOT NULL,
  zone_id INTEGER NOT NULL DEFAULT 0,
  n INTEGER NOT NULL,
  sum_mbar INTEGER NOT NULL,
  min_mbar INTEGER NOT NULL,
  max_mbar INTEGER NOT NULL,
  PRIMARY KEY (device_id, sensor_id, ts, zone_id)
) WITHOUT ROWID;
""",
    # 4 (0.6.0, ADR-057): any quantity. A series is one sensor measuring one thing in one unit, so a sensor that changes
    # its type or unit starts a new one. Values are in the stored unit of the type (pressure: mbar, others: the unit).
    # n_limit counts the readings at the end of the measuring range. The pressure readings are taken over as they are.
    4: """
ALTER TABLE sensor_minutes RENAME TO sensor_minutes_v3;
CREATE TABLE sensor_series (
  id INTEGER PRIMARY KEY,
  device_id TEXT NOT NULL,
  sensor_id INTEGER NOT NULL,
  type TEXT NOT NULL,
  unit TEXT NOT NULL,
  UNIQUE (device_id, sensor_id, type, unit)
);
CREATE TABLE sensor_minutes (
  series_id INTEGER NOT NULL REFERENCES sensor_series(id) ON DELETE CASCADE,
  ts INTEGER NOT NULL,
  zone_id INTEGER NOT NULL DEFAULT 0,
  n INTEGER NOT NULL,
  sum REAL NOT NULL,
  min REAL NOT NULL,
  max REAL NOT NULL,
  n_limit INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (series_id, ts, zone_id)
) WITHOUT ROWID;
INSERT INTO sensor_series(device_id,sensor_id,type,unit)
  SELECT DISTINCT device_id, sensor_id, 'pressure', 'bar' FROM sensor_minutes_v3;
INSERT INTO sensor_minutes(series_id,ts,zone_id,n,sum,min,max)
  SELECT s.id, m.ts, m.zone_id, m.n, m.sum_mbar, m.min_mbar, m.max_mbar
  FROM sensor_minutes_v3 m JOIN sensor_series s ON s.device_id=m.device_id AND s.sensor_id=m.sensor_id;
DROP TABLE sensor_minutes_v3;
""",
}


def now() -> int:
    return int(time.time())


class Database:
    def __init__(self, path: Path):
        self.path = path
        path.parent.mkdir(parents=True, exist_ok=True)
        self._lock = threading.RLock()
        self.conn = sqlite3.connect(str(path), check_same_thread=False, isolation_level=None, timeout=10)
        self.conn.row_factory = sqlite3.Row
        self.conn.execute("PRAGMA journal_mode=WAL")
        self.conn.execute("PRAGMA foreign_keys=ON")
        self.conn.execute("PRAGMA synchronous=NORMAL")
        self.migrate()
        # Not a migration: an index changes nothing for an older server, so going back stays possible.
        self.conn.execute("CREATE INDEX IF NOT EXISTS events_by_time ON events(COALESCE(utc, received_at) DESC, seq DESC)")
        try:
            path.chmod(0o600)
        except OSError:
            pass

    def migrate(self) -> None:
        with self._lock:
            ver = self.conn.execute("PRAGMA user_version").fetchone()[0]
            if ver > SCHEMA_VERSION:
                raise RuntimeError(f"database schema {ver} is newer than this server ({SCHEMA_VERSION})")
            for v in range(ver + 1, SCHEMA_VERSION + 1):
                self.conn.execute("BEGIN")
                for stmt in _split_sql(MIGRATIONS[v]):
                    self.conn.execute(stmt)
                self.conn.execute(f"PRAGMA user_version={v}")
                self.conn.execute("COMMIT")

    def close(self) -> None:
        with self._lock:
            self.conn.close()

    # -- helpers ---------------------------------------------------------------------------------------------
    def q(self, sql: str, args: Iterable[Any] = ()) -> list[sqlite3.Row]:
        with self._lock:
            return self.conn.execute(sql, tuple(args)).fetchall()

    def one(self, sql: str, args: Iterable[Any] = ()) -> sqlite3.Row | None:
        with self._lock:
            return self.conn.execute(sql, tuple(args)).fetchone()

    def x(self, sql: str, args: Iterable[Any] = ()) -> sqlite3.Cursor:
        with self._lock:
            return self.conn.execute(sql, tuple(args))

    @contextmanager
    def reader(self) -> Iterator["Reader"]:
        """A connection of its own for one long query in a worker thread: with the shared one, its lock would stop the
        event loop (MQTT, STOP) until the query is done (audit S-22). WAL lets it read beside the writes."""
        conn = sqlite3.connect(f"file:{self.path}?mode=ro", uri=True, timeout=10)
        try:
            conn.row_factory = sqlite3.Row
            yield Reader(conn)
        finally:
            conn.close()

    def tx(self) -> "_Tx":
        return _Tx(self)

    def get_setting(self, key: str, default: Any = None) -> Any:
        r = self.one("SELECT value FROM settings WHERE key=?", (key,))
        return json.loads(r["value"]) if r else default

    def set_setting(self, key: str, value: Any) -> None:
        self.x("INSERT INTO settings(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
               (key, json.dumps(value)))

    def audit(self, action: str, user: dict | None = None, device_id: str = "", detail: str = "") -> None:
        self.x("INSERT INTO audit(at,user_id,username,action,device_id,detail) VALUES(?,?,?,?,?,?)",
               (now(), user["id"] if user else None, user["username"] if user else "", action, device_id,
                detail[:500]))

    def backup_to(self, target: Path) -> None:
        """Consistent online copy (sqlite3 backup API) through a separate read connection: WAL lets it run beside
        the live connection, so a backup in a worker thread never holds the lock the event loop needs (audit B-12)."""
        src = sqlite3.connect(str(self.path), timeout=10)  # used for reading only
        dst = sqlite3.connect(str(target))
        try:
            src.backup(dst)
        finally:
            dst.close()
            src.close()


class Reader:
    """The reading half of Database on a connection of its own."""

    def __init__(self, conn: sqlite3.Connection):
        self.conn = conn

    def q(self, sql: str, args: Iterable[Any] = ()) -> list[sqlite3.Row]:
        return self.conn.execute(sql, tuple(args)).fetchall()

    def one(self, sql: str, args: Iterable[Any] = ()) -> sqlite3.Row | None:
        return self.conn.execute(sql, tuple(args)).fetchone()

    get_setting = Database.get_setting


class _Tx:
    def __init__(self, db: Database):
        self.db = db

    def __enter__(self) -> sqlite3.Connection:
        self.db._lock.acquire()
        try:
            self.db.conn.execute("BEGIN IMMEDIATE")
        except BaseException:
            self.db._lock.release()  # __exit__ does not run: every other thread would wait for the lock forever
            raise
        return self.db.conn

    def __exit__(self, exc_type, exc, tb) -> None:
        conn = self.db.conn
        try:
            if exc_type is None:
                conn.execute("COMMIT")
        finally:
            try:
                # Also after a failed COMMIT (full disk). Some errors end the transaction by themselves.
                if conn.in_transaction:
                    conn.execute("ROLLBACK")
            finally:
                self.db._lock.release()


def _split_sql(script: str) -> list[str]:
    return [s.strip() for s in script.split(";") if s.strip()]
