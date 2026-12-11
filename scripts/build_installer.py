#!/usr/bin/env python3
"""Builds the static ESP Web Tools installer site (GitHub Pages) from firmware release trees.

  build_installer.py --out _site --release <dist dir>:<status>[:<tag>] [--release ...] [--repo owner/name]

<dist dir> is an unpacked dist/<version>/ (from scripts/build.sh or a release zip); <status> is
`prerelease` (UNVERIFIED_HARDWARE), `stable` (promoted after a passed HIL report) or `local`.
Every flash file is checked against the manifest's SHA-256 before it is copied. ESP Web Tools is vendored
from the npm tarball pinned in installer/vendor.lock (sha512 verified). Nothing is flashed here."""
import argparse
import base64
import hashlib
import io
import json
import pathlib
import re
import shutil
import sys
import tarfile
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
CACHE = ROOT / ".tools" / "dl"
SEMVER = re.compile(r"^(\d+)\.(\d+)\.(\d+)(?:-(.+))?$")


def fail(msg: str) -> None:
    print(f"ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def vendor_esp_web_tools(out: pathlib.Path) -> str:
    line = next(ln for ln in (ROOT / "installer/vendor.lock").read_text().splitlines()
                if ln.strip() and not ln.startswith("#"))
    name, version, url, integrity = line.split()
    CACHE.mkdir(parents=True, exist_ok=True)
    tgz = CACHE / f"{name}-{version}.tgz"
    if not tgz.exists():
        if not url.startswith("https://registry.npmjs.org/"):
            fail("vendor.lock: unexpected registry")
        with urllib.request.urlopen(url, timeout=60) as r:  # noqa: S310 - pinned https registry URL
            tgz.write_bytes(r.read())
    algo, b64 = integrity.split("-", 1)
    if algo != "sha512" or base64.b64encode(hashlib.sha512(tgz.read_bytes()).digest()).decode() != b64:
        tgz.unlink()
        fail(f"{name} {version}: integrity mismatch")
    dest = out / "vendor" / name
    dest.mkdir(parents=True)
    with tarfile.open(tgz) as t:
        for m in t.getmembers():
            if not m.isfile():
                continue
            if m.name.startswith("package/dist/web/") or m.name == "package/LICENSE":
                rel = m.name.removeprefix("package/dist/web/").removeprefix("package/")
                if "/" in rel or ".." in rel:
                    continue
                (dest / rel).write_bytes(t.extractfile(m).read())
    if not (dest / "install-button.js").exists():
        fail(f"{name}: install-button.js missing in the tarball")
    return version


def add_release(out: pathlib.Path, dist: pathlib.Path, status: str, tag: str) -> dict:
    m = json.loads((dist / "manifest.json").read_text())
    version = m["version"]
    if not SEMVER.match(version):
        fail(f"{dist}: invalid version {version}")
    if m.get("target") != "esp32s3":
        fail(f"{dist}: unexpected target {m.get('target')}")
    entry = {"version": version, "tag": tag or f"v{version}", "status": status,
             "hw_status": m.get("status", "UNVERIFIED_HARDWARE"), "git_commit": m["git_commit"],
             "built_utc": m.get("built_utc", ""), "images": {}}
    for image in ("commissioning", "controller"):
        img = m["images"][image]
        if img["chip"] != "esp32s3":
            fail(f"{dist}: {image} is not an esp32s3 image")
        target = out / "firmware" / version / image
        target.mkdir(parents=True)
        parts, app_sha = [], ""
        for addr, f in sorted(img["flash_files"].items(), key=lambda kv: int(kv[0], 16)):
            data = (dist / f["file"]).read_bytes()
            if hashlib.sha256(data).hexdigest() != f["sha256"] or len(data) != f["size"]:
                fail(f"{dist}: {f['file']} does not match the manifest")
            name = pathlib.Path(f["file"]).name
            (target / name).write_bytes(data)
            parts.append({"path": name, "offset": int(addr, 16)})
            if name.endswith(f"-{version}.bin"):
                app_sha = f["sha256"]
        label = "stable" if status == "stable" else m.get("status", "UNVERIFIED_HARDWARE")
        (target / "manifest.json").write_text(json.dumps({
            "name": f"GardenControl {image} {version} ({label})",
            "version": version,
            "new_install_prompt_erase": True,
            "builds": [{"chipFamily": "ESP32-S3", "parts": parts}],
        }, indent=2) + "\n")
        entry["images"][image] = {"manifest": f"firmware/{version}/{image}/manifest.json", "app_sha256": app_sha,
                                  "flash_size": img["flash_settings"]["flash_size"]}
    return entry


def sort_key(e: dict):
    a, b, c, pre = SEMVER.match(e["version"]).groups()
    return (e["status"] == "stable", int(a), int(b), int(c), pre is None, pre or "")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True, type=pathlib.Path)
    ap.add_argument("--release", action="append", default=[])
    ap.add_argument("--repo", default="")
    a = ap.parse_args()
    if a.out.exists():
        shutil.rmtree(a.out)
    a.out.mkdir(parents=True)
    for f in ("index.html", "app.js", "style.css"):
        shutil.copy2(ROOT / "installer" / f, a.out / f)
    (a.out / ".nojekyll").write_text("")
    ewt = vendor_esp_web_tools(a.out)
    releases = []
    for spec in a.release:
        parts = spec.split(":")
        dist, status, tag = pathlib.Path(parts[0]), parts[1], (parts[2] if len(parts) > 2 else "")
        if status not in ("prerelease", "stable", "local"):
            fail(f"unknown status {status}")
        releases.append(add_release(a.out, dist, status, tag))
    releases.sort(key=sort_key, reverse=True)
    index = {"repo": a.repo, "esp_web_tools": ewt, "releases": releases}
    buf = io.StringIO()
    json.dump(index, buf, indent=2)
    (a.out / "firmware").mkdir(exist_ok=True)
    (a.out / "firmware" / "index.json").write_text(buf.getvalue() + "\n")
    print(f"installer site: {a.out} ({len(releases)} release(s), esp-web-tools {ewt})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
