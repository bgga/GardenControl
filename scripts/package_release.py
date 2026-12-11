#!/usr/bin/env python3
"""Builds the GitHub Release payload from a packaged firmware tree (scripts/build.sh -> dist/<version>/).

  release/<version>/
    gardencontrol-firmware-<version>.zip      whole dist/<version>/ (both images, manifest, SHA256SUMS, FLASHING.md,
                                              third-party notices) - deterministic zip
    gardencontrol-controller-<version>.bin     application images (also inside the zip)
    gardencontrol-commissioning-<version>.bin
    gardencontrol-<version>-manifest.json     flash manifest (addresses, SHA256, toolchain, git commit)
    gardencontrol-server-<version>.tar.gz     server installation package (only with --server-image)
    SHA256SUMS                                checksums of all files above
    release-notes.md                          body for the GitHub Release (not uploaded as an asset)

Never flashes and never publishes anything. Usage:
  package_release.py --dist dist/0.3.0 [--tag v0.3.0] [--require-clean] [--server-image ghcr.io/<owner>/gardencontrol-server]
                     [--root .] [--out release/0.3.0]"""
import argparse
import hashlib
import io
import json
import pathlib
import re
import sys
import tarfile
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


def release_compose(text: str, image: str) -> str:
    """compose.yaml -> installation variant: published image instead of a local build, no SIMULATOR profile."""
    out, skip_indent = [], None
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("  # ---- SIMULATOR demo"):
            # Drop the simulator services up to the next top-level key.
            while i < len(lines) and not re.match(r"^[a-z]", lines[i]):
                i += 1
            continue
        if skip_indent is not None:
            if line.strip() == "" or len(line) - len(line.lstrip()) > skip_indent:
                i += 1
                continue
            skip_indent = None
        if re.match(r"^    build:\s*$", line):
            skip_indent = 4
            i += 1
            continue
        if re.match(r"^    image: gardencontrol-server:", line):
            line = f"    image: {image}"
        if re.match(r"^  simdata:\s*$", line):
            i += 1
            continue
        out.append(line)
        i += 1
    result = "\n".join(out) + "\n"
    if "build:" in result or "gardencontrol-simulator" in result or image not in result:
        fail("compose.yaml has an unexpected structure; update release_compose()")
    return result


def server_package(root: pathlib.Path, version: str, image: str, dest: pathlib.Path) -> None:
    files = {
        "compose.yaml": release_compose((root / "compose.yaml").read_text(), image).encode(),
        "compose.traefik.yaml": (root / "compose.traefik.yaml").read_bytes(),
        ".env.example": (root / ".env.example").read_bytes(),
        "deploy/mosquitto.conf": (root / "server/deploy/mosquitto.conf").read_bytes(),
        "deploy/mosquitto.acl": (root / "server/deploy/mosquitto.acl").read_bytes(),
        "deploy/mqtt_password.example": (root / "server/deploy/mqtt_password.example").read_bytes(),
        "SERVER.md": (root / "docs/SERVER.md").read_bytes(),
        "INSTALL.md": f"""# GardenControl Server {version} - installation package

Image: `{image}` (GitHub Container Registry; no `latest` tag is published).
The controllers keep working without the server; the server never bypasses controller safety.

```bash
tar -xzf gardencontrol-server-{version}.tar.gz && cd gardencontrol-server-{version}
cp .env.example .env            # set GC_MQTT_HOST etc. (SERVER.md)
docker compose pull && docker compose up -d      # http://127.0.0.1:8088/
docker compose logs server | grep "SETUP CODE"
```

Verify the image provenance (GitHub CLI): `gh attestation verify oci://{image} --repo <owner>/GardenControl`.
The bundled broker (profile `mqtt`) and the Traefik overlay are described in SERVER.md. The SIMULATOR demo
profile is not part of this package (build it from the source repository).
""".encode(),
    }
    # compose.yaml mounts ./server/deploy/...; keep that layout inside the package.
    files = {(f"server/{k}" if k.startswith("deploy/") else k): v for k, v in files.items()}
    with tarfile.open(dest, "w:gz", format=tarfile.PAX_FORMAT) as t:
        for name in sorted(files):
            info = tarfile.TarInfo(f"gardencontrol-server-{version}/{name}")
            info.size, info.mtime, info.mode = len(files[name]), 315532800, 0o644
            info.uid = info.gid = 0
            info.uname = info.gname = "root"
            t.addfile(info, io.BytesIO(files[name]))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", required=True, type=pathlib.Path)
    ap.add_argument("--tag", default="")
    ap.add_argument("--require-clean", action="store_true")
    ap.add_argument("--server-image", default="")
    ap.add_argument("--root", default=".", type=pathlib.Path)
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
    image_ref = ""
    if a.server_image:
        image_ref = f"{a.server_image.lower()}:{version}"
        server_package(a.root, version, image_ref, out / f"gardencontrol-server-{version}.tar.gz")

    sums = [f"{sha256(p.read_bytes())}  {p.name}" for p in sorted(out.iterdir())]
    (out / "SHA256SUMS").write_text("\n".join(sums) + "\n")

    apps = {img: next(v for v in m["images"][img]["flash_files"].values() if v["file"].endswith(f"-{version}.bin"))
            for img in ("controller", "commissioning")}
    status = m.get("status", "UNVERIFIED_HARDWARE")
    notes = [
        f"## GardenControl {version} — {status}",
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
    ]
    if image_ref:
        notes.append(f"- Server image: `{image_ref}` (digest below)")
    notes += [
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
