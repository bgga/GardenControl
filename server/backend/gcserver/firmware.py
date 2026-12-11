"""Firmware image registry. Images are checked (ESP32 image magic, esp_app_desc_t) and stored with SHA-256.
Distribution to controllers needs OTA in the firmware, which is not implemented yet (P1): the registry
reports this explicitly instead of pretending to update anything."""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path

from .db import Database, now

MAX_IMAGE = 0x300000           # ota_0/ota_1 partition size (partitions.csv)
ESP_IMAGE_MAGIC = 0xE9
APP_DESC_MAGIC = 0xABCD5432
OTA_AVAILABLE = False          # firmware side: docs/REQUIREMENTS.md P1 "OTA przez lokalne WWW"


def parse_image(data: bytes) -> dict | str:
    if len(data) < 256 or len(data) > MAX_IMAGE:
        return "bad_size"
    if data[0] != ESP_IMAGE_MAGIC:
        return "not_esp_image"
    # esp_image_header_t (24 B) + first segment header (8 B) -> esp_app_desc_t
    off = 32
    magic, = struct.unpack_from("<I", data, off)
    if magic != APP_DESC_MAGIC:
        return "no_app_descriptor"

    def cstr(o: int, n: int) -> str:
        return data[o:o + n].split(b"\x00", 1)[0].decode("ascii", "replace")

    return {"version": cstr(off + 16, 32), "project": cstr(off + 48, 32), "idf": cstr(off + 112, 32),
            "chip_id": data[12] | (data[13] << 8)}


def store(db: Database, data_dir: Path, data: bytes, notes: str, user: dict | None) -> dict:
    info = parse_image(data)
    if isinstance(info, str):
        return {"error": info}
    if info["project"] != "gardencontrol":
        return {"error": "wrong_project", "project": info["project"]}
    if info["chip_id"] != 9:  # ESP_CHIP_ID_ESP32S3
        return {"error": "wrong_chip", "chip_id": info["chip_id"]}
    sha = hashlib.sha256(data).hexdigest()
    d = data_dir / "firmware"
    d.mkdir(parents=True, exist_ok=True)
    (d / f"{sha}.bin").write_bytes(data)
    db.x("""INSERT OR IGNORE INTO firmware_images(version,board,sha256,size,filename,notes,uploaded_at,uploaded_by)
            VALUES(?,?,?,?,?,?,?,?)""", (info["version"], "waveshare-esp32-s3-eth-8di-8ro", sha, len(data),
                                       f"{sha}.bin", notes[:500], now(), user["id"] if user else None))
    db.audit("firmware_upload", user, "", f"{info['version']} {sha[:12]}")
    return {"ok": True, "sha256": sha, **info}


def listing(db: Database) -> dict:
    imgs = [dict(r) for r in db.q("SELECT id,version,board,sha256,size,notes,uploaded_at FROM firmware_images "
                                  "ORDER BY uploaded_at DESC")]
    devs = [dict(r) for r in db.q("SELECT device_id,name,fw_version,proto,simulated FROM devices WHERE adopted=1")]
    return {"images": imgs, "devices": devs, "ota_available": OTA_AVAILABLE,
            "ota_note": "controller firmware has no OTA yet (P1); flash over USB using dist/<version>/FLASHING.md"}
