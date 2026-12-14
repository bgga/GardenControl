#!/usr/bin/env python3
"""Builds the GitHub Release payload from a packaged firmware tree (scripts/build.sh -> dist/<version>/).

  release/<version>/
    gardencontrol-firmware-<version>.zip      whole dist/<version>/ (both images, manifest, SHA256SUMS, FLASHING.md,
                                              third-party notices) - deterministic zip
    gardencontrol-controller-<version>.bin     application images (also inside the zip)
    gardencontrol-commissioning-<version>.bin
    gardencontrol-<version>-manifest.json     flash manifest (addresses, SHA256, toolchain, git commit)
    SHA256SUMS                                checksums of all files above
    release-notes.md                          body for the GitHub Release (not uploaded as an asset)

Firmware only: the server has its own version and releases (server/VERSION, tags server-vX.Y.Z,
scripts/package_server_release.py, ADR-038). Never flashes and never publishes anything. Usage:
  package_release.py --dist dist/0.3.0 [--tag v0.3.0] [--require-clean] [--out release/0.3.0]"""
import argparse
import hashlib
import json
import pathlib
import re
import sys
import zipfile

FIXED_TIME = (1980, 1, 1, 0, 0, 0)  # deterministic archives
TAG_RE = re.compile(r"^v(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)$")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def fail(msg: str) -> None:
    print(f"ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def verify_dist(dist: pathlib.Path) -> dict:
    manifest = json.loads((dist / "manifest.json").read_text())
    for line in (dist / "SHA256SUMS").read_text().splitlines():
        digest, name = line.split(None, 1)
        if sha256((dist / name.strip()).read_bytes()) != digest:
            fail(f"checksum mismatch in {dist}: {name}")
    return manifest


def deterministic_zip(src: pathlib.Path, dest: pathlib.Path, prefix: str) -> None:
    with zipfile.ZipFile(dest, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for p in sorted(x for x in src.rglob("*") if x.is_file()):
            info = zipfile.ZipInfo(f"{prefix}/{p.relative_to(src).as_posix()}", FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, p.read_bytes())


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", required=True, type=pathlib.Path)
    ap.add_argument("--tag", default="")
    ap.add_argument("--require-clean", action="store_true")
    ap.add_argument("--out", type=pathlib.Path)
    a = ap.parse_args()

    m = verify_dist(a.dist)
    version = m["version"]
    if a.dist.name != version:
        fail(f"dist directory {a.dist.name} does not match manifest version {version}")
    if a.tag:
        tm = TAG_RE.match(a.tag)
        if not tm or tm.group(1) != version:
            fail(f"tag {a.tag} does not match version {version}")
    if a.require_clean and m.get("git_dirty"):
        fail("firmware was built from a dirty tree")
    out = a.out or pathlib.Path("release") / version
    out.mkdir(parents=True, exist_ok=True)
    for old in out.iterdir():
        old.unlink()

    deterministic_zip(a.dist, out / f"gardencontrol-firmware-{version}.zip", f"gardencontrol-firmware-{version}")
    for image in ("controller", "commissioning"):
        app = a.dist / image / f"gardencontrol-{image}-{version}.bin"
        (out / app.name).write_bytes(app.read_bytes())
    (out / f"gardencontrol-{version}-manifest.json").write_bytes((a.dist / "manifest.json").read_bytes())

    sums = [f"{sha256(p.read_bytes())}  {p.name}" for p in sorted(out.iterdir())]
    (out / "SHA256SUMS").write_text("\n".join(sums) + "\n")

    apps = {img: next(v for v in m["images"][img]["flash_files"].values() if v["file"].endswith(f"-{version}.bin"))
            for img in ("controller", "commissioning")}
    status = m.get("status", "UNVERIFIED_HARDWARE")
    notes = [
        f"## GardenControl Firmware {version} — {status}",
        "",
        "> **Pre-release, not hardware-validated.** Built and tested on the host and in the SIMULATOR only. "
        "Do not connect solenoid valves or other loads before the hardware gate in "
        "`docs/HARDWARE_VALIDATION.md` has passed. Flash the commissioning image first (see `FLASHING.md` "
        "in the firmware zip). This release is promoted to *stable* only by the manual "
        "`Promote release` workflow after a passed HIL report.",
        "",
        f"- Git commit: `{m['git_commit']}`{' (dirty tree)' if m.get('git_dirty') else ''}",
        f"- Toolchain: ESP-IDF {m['toolchain']['esp_idf']} (`{m['toolchain']['esp_idf_commit'][:12]}`), "
        f"xtensa-esp-elf {', '.join(m['toolchain']['xtensa_esp_elf'])}",
        f"- Controller app SHA-256: `{apps['controller']['sha256']}`",
        f"- Commissioning app SHA-256: `{apps['commissioning']['sha256']}`",
        "- GardenControl Server is released separately (tags `server-vX.Y.Z`, ADR-038).",
        "",
        "Verify downloads: `sha256sum -c SHA256SUMS`; build provenance: "
        "`gh attestation verify <file> --repo <owner>/GardenControl`.",
        "",
        "### SHA256SUMS",
        "```",
        *sums,
        "```",
    ]
    (out / "release-notes.md").write_text("\n".join(notes) + "\n")
    print(f"release payload: {out}")
    print("\n".join(sums))
    return 0


if __name__ == "__main__":
    sys.exit(main())
