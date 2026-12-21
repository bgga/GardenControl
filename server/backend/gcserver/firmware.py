"""Firmware image registry and OTA distribution (ADR-034).

Images are checked (ESP32 image magic, esp_app_desc_t, chip, project, GardenControl image kind marker) and stored
with SHA-256. Only images imported from a GitHub release of ``settings.releases_repo`` and matching that release's
SHA256SUMS are *verified*; only verified controller images may be sent to a controller. A manual upload stays in the
registry for reference. The import dialog offers the firmware releases of that repository (list_releases, ADR-039).
The controller itself decides whether it accepts the update (disarmed, idle, image kind,
SHA-256, trial boot with rollback) and the server's API token needs the firmware permission set on the controller.
Build-provenance attestations are not verified here (no Sigstore client in the server image)."""
from __future__ import annotations

import asyncio
import hashlib
import json
import logging
import re
import struct
import time
from datetime import datetime
from pathlib import Path

import httpx

from .db import Database, now
from .rest_client import DeviceNoAnswer, DeviceUnreachable

MAX_IMAGE = 0x300000           # ota_0/ota_1 partition size (partitions.csv)
ESP_IMAGE_MAGIC = 0xE9
APP_DESC_MAGIC = 0xABCD5432
OTA_AVAILABLE = True           # controller firmware >= 0.4.0 (caps "ota_v1")
# Release tags: vX.Y.Z or vX.Y.Z-(alpha|beta|rc).N, numbers without leading zeros.
TAG_RE = re.compile(r"v(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})(?:-(alpha|beta|rc)\.(0|[1-9][0-9]{0,3}))?")
_PRERELEASE = {"alpha": "alpha", "beta": "beta", "rc": "rc"}


def release_version(tag: str) -> str | None:
    """Version of a release tag, or None. The result is rebuilt from integers and constant labels, so no text of the
    request reaches the download URL (it cannot add a path segment, query or line break)."""
    m = TAG_RE.fullmatch(tag or "")
    if not m:
        return None
    version = f"{int(m.group(1))}.{int(m.group(2))}.{int(m.group(3))}"
    if m.group(4):
        version += f"-{_PRERELEASE[m.group(4)]}.{int(m.group(5))}"
    return version
# Same markers as gc::ImageKindScanner (components/gc_core/src/ota.cpp).
_MARKERS = {"controller": b"GC-IMAGE-KIND:" + b"controller;", "commissioning": b"GC-IMAGE-KIND:" + b"commissioning;"}
GITHUB = "https://github.com"
log = logging.getLogger("gcserver.firmware")


def image_kind(data: bytes) -> str:
    found = [k for k, m in _MARKERS.items() if m in data]
    return found[0] if len(found) == 1 else ("ambiguous" if found else "")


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
            "chip_id": data[12] | (data[13] << 8), "kind": image_kind(data)}


def store(db: Database, data_dir: Path, data: bytes, notes: str, user: dict | None, source: str = "upload",
          release_tag: str = "", verified: bool = False) -> dict:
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
    # The same bytes imported from a release later upgrade a manual upload to verified (never the reverse).
    db.x("""INSERT INTO firmware_images(version,board,sha256,size,filename,notes,uploaded_at,uploaded_by,
                                        source,release_tag,verified,kind)
            VALUES(?,?,?,?,?,?,?,?,?,?,?,?)
            ON CONFLICT(sha256) DO UPDATE SET
              verified=MAX(verified, excluded.verified),
              source=CASE WHEN excluded.verified > verified THEN excluded.source ELSE source END,
              release_tag=CASE WHEN excluded.verified > verified THEN excluded.release_tag ELSE release_tag END,
              kind=excluded.kind""",
         (info["version"], "waveshare-esp32-s3-eth-8di-8ro", sha, len(data), f"{sha}.bin", notes[:500], now(),
          user["id"] if user else None, source, release_tag, 1 if verified else 0, info["kind"]))
    db.audit("firmware_import" if verified else "firmware_upload", user, "", f"{info['version']} {sha[:12]}")
    return {"ok": True, "sha256": sha, "verified": verified, **info}


def _sums(text: str) -> dict[str, str]:
    out = {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) == 2 and re.fullmatch(r"[0-9a-f]{64}", parts[0]):
            out[parts[1].lstrip("*")] = parts[0]
    return out


async def import_release(db: Database, data_dir: Path, repo: str, tag: str, user: dict | None,
                         transport: httpx.AsyncBaseTransport | None = None) -> dict:
    """Downloads gardencontrol-controller-<version>.bin of release <tag> and keeps it only if its SHA-256 is the
    one listed in the release's SHA256SUMS. Outbound request: only on this explicit admin action."""
    version = release_version(tag)
    if version is None:
        return {"error": "bad_tag"}
    tag = f"v{version}"
    name = f"gardencontrol-controller-{version}.bin"
    base = f"{GITHUB}/{repo}/releases/download/{tag}/"
    try:
        async with httpx.AsyncClient(timeout=httpx.Timeout(30.0), follow_redirects=True, transport=transport,
                                     headers={"User-Agent": "gardencontrol-server"}) as cl:
            r = await cl.get(base + "SHA256SUMS")
            if r.status_code == 404:
                return {"error": "release_not_found", "tag": tag}
            if r.status_code != 200 or len(r.content) > 64 * 1024:
                return {"error": "release_download_failed", "status": r.status_code}
            want = _sums(r.text).get(name)
            if not want:
                return {"error": "release_without_controller_image", "tag": tag}
            data = bytearray()
            async with cl.stream("GET", base + name) as resp:
                if resp.status_code != 200:
                    return {"error": "release_download_failed", "status": resp.status_code}
                if resp.url.scheme != "https":
                    return {"error": "release_download_failed", "detail": "redirect_not_https"}
                async for chunk in resp.aiter_bytes():
                    data += chunk
                    if len(data) > MAX_IMAGE:
                        return {"error": "bad_size"}
    except httpx.HTTPError as e:
        return {"error": "release_download_failed", "detail": type(e).__name__}
    data = bytes(data)
    if hashlib.sha256(data).hexdigest() != want:
        return {"error": "release_sha256_mismatch"}
    info = parse_image(data)
    if isinstance(info, dict) and info["version"] != version:
        return {"error": "release_version_mismatch", "version": info["version"]}
    if isinstance(info, dict) and info["kind"] != "controller":
        return {"error": "not_ota_image", "kind": info["kind"]}
    return await asyncio.to_thread(store, db, data_dir, data, f"GitHub {repo} {tag}", user, "github", tag, True)


def listing(db: Database, jobs: dict | None = None) -> dict:
    imgs = [dict(r) for r in db.q("SELECT id,version,board,sha256,size,notes,uploaded_at,source,release_tag,verified,"
                                  "kind FROM firmware_images ORDER BY uploaded_at DESC")]
    devs = [dict(r) for r in db.q("SELECT device_id,name,fw_version,proto,simulated FROM devices WHERE adopted=1")]
    return {"images": imgs, "devices": devs, "ota_available": OTA_AVAILABLE, "jobs": dict(jobs or {})}


# ---- release list (Settings -> Firmware) ----------------------------------------------------------------------
GITHUB_API = "https://api.github.com"
RELEASES_PAGE = 50                 # newest releases of the repository (firmware and server)
RELEASES_MAX_BYTES = 4 * 1024 * 1024
MIN_OTA_VERSION = (0, 4, 0)        # controller images before 0.4.0 cannot be updated over the network
_PRE_RANK = {"alpha": 0, "beta": 1, "rc": 2}


def version_key(version: str) -> tuple[int, int, int, int, int, int]:
    """Sort key of a version made by release_version(): 0.4.0-rc.1 < 0.4.0 < 0.4.1."""
    core, _, pre = version.partition("-")
    major, minor, patch = (int(x) for x in core.split("."))
    if not pre:
        return (major, minor, patch, 1, 0, 0)
    label, _, num = pre.partition(".")
    return (major, minor, patch, 0, _PRE_RANK[label], int(num))


def is_older(version: str, installed: str) -> bool:
    """True when `version` is a release before `installed`. Unknown for other version strings (local builds): False."""
    if not release_version("v" + version) or not release_version("v" + installed):
        return False
    return version_key(version) < version_key(installed)


def _epoch(text: object) -> int:
    if not isinstance(text, str):
        return 0
    try:
        return int(datetime.fromisoformat(text.replace("Z", "+00:00")).timestamp())
    except ValueError:
        return 0


async def list_releases(repo: str, transport: httpx.AsyncBaseTransport | None = None) -> dict:
    """Firmware releases of ``repo`` that the server can import: tag vX.Y.Z[-alpha|beta|rc.N] from 0.4.0 on, with
    the controller image and SHA256SUMS among the assets. Server releases (server-v*, ADR-038), drafts and older
    firmware are left out. Only numbers and flags leave this function (no release text from GitHub)."""
    url = f"{GITHUB_API}/repos/{repo}/releases?per_page={RELEASES_PAGE}"
    headers = {"User-Agent": "gardencontrol-server", "Accept": "application/vnd.github+json",
               "X-GitHub-Api-Version": "2022-11-28"}
    body = bytearray()
    try:
        async with httpx.AsyncClient(timeout=httpx.Timeout(15.0), transport=transport, headers=headers) as cl:
            async with cl.stream("GET", url) as r:
                if r.status_code == 429 or (r.status_code == 403 and r.headers.get("x-ratelimit-remaining") == "0"):
                    reset = r.headers.get("x-ratelimit-reset", "")
                    return {"error": "releases_rate_limited", "reset": int(reset) if reset.isdigit() else 0}
                if r.status_code == 404:
                    return {"error": "releases_repo_not_found", "repo": repo}
                if r.status_code != 200:
                    return {"error": "releases_list_failed", "status": r.status_code}
                async for chunk in r.aiter_bytes():
                    body += chunk
                    if len(body) > RELEASES_MAX_BYTES:
                        return {"error": "releases_list_failed", "detail": "too_large"}
    except httpx.HTTPError as e:
        return {"error": "releases_list_failed", "detail": type(e).__name__}
    try:
        data = json.loads(bytes(body))
    except ValueError:
        return {"error": "releases_list_failed", "detail": "bad_json"}
    if not isinstance(data, list):
        return {"error": "releases_list_failed", "detail": "bad_json"}
    out = []
    for rel in data:
        if not isinstance(rel, dict) or rel.get("draft") is not False:
            continue
        tag = rel.get("tag_name")
        version = release_version(tag) if isinstance(tag, str) else None
        if version is None or version_key(version)[:3] < MIN_OTA_VERSION:
            continue
        assets = rel.get("assets")
        names = {a.get("name") for a in assets if isinstance(a, dict)} if isinstance(assets, list) else set()
        if f"gardencontrol-controller-{version}.bin" not in names or "SHA256SUMS" not in names:
            continue
        out.append({"tag": f"v{version}", "version": version, "prerelease": rel.get("prerelease") is not False,
                    "published_at": _epoch(rel.get("published_at"))})
    out.sort(key=lambda r: version_key(r["version"]), reverse=True)
    return {"releases": out}


class ReleaseCache:
    """Last list_releases() result per server process. Opening Settings -> Firmware again does not query GitHub again
    (the unauthenticated API allows 60 requests per hour and address): a list is kept for TTL_S, a failure for
    ERROR_TTL_S, and an explicit refresh is served from the cache when it is younger than REFRESH_MIN_S."""
    TTL_S = 600
    ERROR_TTL_S = 30
    REFRESH_MIN_S = 30

    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.lock = asyncio.Lock()
        self.entry: tuple[float, float, str, dict] | None = None  # (monotonic, wall clock, repo, result)

    async def get(self, repo: str, transport: httpx.AsyncBaseTransport | None = None,
                  refresh: bool = False) -> tuple[dict, int]:
        """(result, fetched_at as Unix time). One request at a time: concurrent callers wait and reuse it."""
        async with self.lock:
            if self.entry and self.entry[2] == repo:
                at, wall, _, data = self.entry
                limit = self.REFRESH_MIN_S if refresh else (self.ERROR_TTL_S if "error" in data else self.TTL_S)
                if self.clock() - at < limit:
                    return data, int(wall)
            data = await list_releases(repo, transport)
            self.entry = (self.clock(), time.time(), repo, data)
            return data, int(self.entry[1])


# ---- distribution --------------------------------------------------------------------------------------------
UPLOAD_TIMEOUT = httpx.Timeout(connect=3.0, read=240.0, write=180.0, pool=3.0)


async def precheck(mgr, db: Database, device_id: str, image_id: int) -> tuple[dict | None, dict | None]:
    """Returns (job_spec, None) or (None, error). The controller re-checks everything when the upload arrives."""
    img = db.one("SELECT * FROM firmware_images WHERE id=?", (image_id,))
    if img is None:
        return None, {"error": "not_found"}
    if not img["verified"]:
        return None, {"error": "image_not_verified"}
    if img["kind"] != "controller":
        return None, {"error": "not_ota_image", "kind": img["kind"]}
    rest = mgr.rest_client(device_id)
    if rest is None:
        return None, {"error": "rest_not_configured"}
    try:
        info = await rest.get("info", auth=False)
        if "ota_v1" not in (info.body.get("caps") or []):
            return None, {"error": "device_no_ota"}
        st = await rest.get("status")
        if st.status == 401:
            return None, {"error": "token_rejected"}
        body = st.body
        if body.get("mode") != "disarmed" or body.get("phase") != "idle" or body.get("maintenance"):
            return None, {"error": "device_not_idle", "mode": body.get("mode"), "phase": body.get("phase")}
    except (DeviceUnreachable, DeviceNoAnswer) as e:
        return None, {"error": "device_unreachable", "detail": str(e)}
    return {"image_id": image_id, "version": img["version"], "sha256": img["sha256"], "filename": img["filename"],
            "from_version": str((info.body.get("device") or {}).get("fw_version", ""))[:32],
            "boot_id": str(body.get("boot_id", ""))[:16]}, None


NOT_CONFIRMED = "firmware_not_confirmed"
CONFIRM_TIMEOUT_S = 900  # the controller decides within 3 minutes of its start; the rest is for the network and the sync


def new_job(spec: dict) -> dict:
    return {"state": "uploading", "version": spec["version"], "from_version": spec["from_version"],
            "image_id": spec["image_id"], "started": int(time.time()), "error": "", "detail": ""}


def trial_result(job: dict | None, boot_before: str, boot_id: str, fw_version: str, event: dict | None = None) -> str | None:
    """How the trial start of a sent image ended: "" confirmed, an error code, None = not known yet. The controller
    confirms a new version after about a minute (event ota_confirmed) or goes back to the previous one: on its own
    (ota_rollback) or, without any event, when it restarts before that (ADR-032, ADR-059)."""
    if not job or (job["state"] != "restarting" and job["error"] != NOT_CONFIRMED):
        return None
    if event is not None:
        ours = str(event.get("detail", "")) == job["version"] and event.get("boot_id") != boot_before
        return {"ota_confirmed": "", "ota_rollback": "firmware_rolled_back"}.get(str(event.get("code", ""))) if ours else None
    back = job["from_version"] and fw_version == job["from_version"] != job["version"]
    return "firmware_rolled_back" if back and boot_id and boot_id != boot_before else None


async def upload(mgr, data_dir: Path, device_id: str, spec: dict, user: dict | None) -> None:
    """Background job: sends the image; the controller answers only after validating and activating it."""
    job = mgr.fw_jobs[device_id] = new_job(spec)
    mgr.fw_boot[device_id] = spec["boot_id"]
    mgr.hub.publish("firmware_job", {"device_id": device_id, **job})
    rest = mgr.rest_client(device_id)
    try:
        data = await asyncio.to_thread((data_dir / "firmware" / spec["filename"]).read_bytes)
        if rest is None:
            raise DeviceUnreachable("rest_not_configured")
        r = await rest.upload("ota", data, spec["sha256"], UPLOAD_TIMEOUT)
        if r.ok:
            job.update(state="restarting" if r.body.get("restarting") else "done", detail=str(r.body.get("version", "")))
        elif r.status == 403 and r.error == "session_required":
            # The controller refused the server's token: it was created without the firmware permission.
            job.update(state="failed", error="firmware_permission_missing", detail=r.error)
        else:
            job.update(state="failed", error=r.error or f"http_{r.status}", detail=str(r.body.get("message", ""))[:200])
    except (DeviceUnreachable, DeviceNoAnswer) as e:
        job.update(state="failed", error="device_unreachable", detail=str(e))
    except OSError as e:
        job.update(state="failed", error="image_missing", detail=type(e).__name__)
    except Exception as e:  # noqa: BLE001 - a stuck "uploading" job would block every later update of this device
        log.exception("firmware upload to %s failed", device_id.replace("\r", "").replace("\n", ""))
        job.update(state="failed", error="internal_error", detail=type(e).__name__)
    job["finished"] = int(time.time())
    mgr.db.audit("firmware_sent" if job["state"] != "failed" else "firmware_send_failed", user, device_id,
                 f"{spec['version']} {job['error']}".strip())
    mgr.hub.publish("firmware_job", {"device_id": device_id, **job})
    if job["state"] == "restarting":
        mgr.request_sync(device_id, "firmware_update")
