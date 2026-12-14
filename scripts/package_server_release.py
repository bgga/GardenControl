#!/usr/bin/env python3
"""Builds the GitHub Release payload of a GardenControl Server release (tag server-vX.Y.Z, ADR-038).

  release-server/<version>/
    gardencontrol-server-<version>.tar.gz     installation package: compose.yaml with the published GHCR image
                                              (no local build, no SIMULATOR profile), compose.traefik.yaml,
                                              .env.example, Mosquitto configuration, SERVER.md, INSTALL.md
    SHA256SUMS                                checksum of the package
    release-notes.md                          body for the GitHub Release (not uploaded as an asset)

The server version comes from server/VERSION; the firmware has its own version (root VERSION) and releases.
Never builds or pushes an image and never publishes anything. Usage:
  package_server_release.py --image ghcr.io/<owner>/gardencontrol-server [--tag server-v0.5.0] [--root .]
                            [--out release-server/0.5.0]"""
import argparse
import hashlib
import io
import pathlib
import re
import sys
import tarfile

TAG_RE = re.compile(r"^server-v(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def fail(msg: str) -> None:
    print(f"ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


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
The server has its own version; controller firmware is released separately (tags `vX.Y.Z`).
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
    ap.add_argument("--image", required=True, help="image name without tag, e.g. ghcr.io/<owner>/gardencontrol-server")
    ap.add_argument("--tag", default="")
    ap.add_argument("--root", default=".", type=pathlib.Path)
    ap.add_argument("--out", type=pathlib.Path)
    a = ap.parse_args()

    version = (a.root / "server" / "VERSION").read_text().strip()
    if not VERSION_RE.match(version):
        fail(f"server/VERSION is not a version: {version!r}")
    if a.tag:
        tm = TAG_RE.match(a.tag)
        if not tm or tm.group(1) != version:
            fail(f"tag {a.tag} does not match server/VERSION {version}")
    if ":" in a.image.rsplit("/", 1)[-1]:
        fail("--image takes the image name without a tag")
    image_ref = f"{a.image.lower()}:{version}"
    out = a.out or pathlib.Path("release-server") / version
    out.mkdir(parents=True, exist_ok=True)
    for old in out.iterdir():
        old.unlink()

    server_package(a.root, version, image_ref, out / f"gardencontrol-server-{version}.tar.gz")
    sums = [f"{sha256(p.read_bytes())}  {p.name}" for p in sorted(out.iterdir())]
    (out / "SHA256SUMS").write_text("\n".join(sums) + "\n")

    notes = [
        f"## GardenControl Server {version}",
        "",
        "Optional central server for GardenControl controllers (Docker). Server releases are independent of the "
        "controller firmware (tags `vX.Y.Z`, hardware gate and *Promote* there); a server release never changes a "
        "controller and cannot bypass its safety. Controller compatibility: protocol `proto` and `caps` "
        "(`docs/PROTOCOL.md`, `docs/SERVER.md`).",
        "",
        f"- Image: `{image_ref}` (digest below; no `latest` tag)",
        f"- Installation package: `gardencontrol-server-{version}.tar.gz` (`INSTALL.md` inside)",
        "",
        "Verify downloads: `sha256sum -c SHA256SUMS`; build provenance: "
        "`gh attestation verify <file> --repo <owner>/GardenControl` and "
        f"`gh attestation verify oci://{image_ref} --repo <owner>/GardenControl`.",
        "",
        "### SHA256SUMS",
        "```",
        *sums,
        "```",
    ]
    (out / "release-notes.md").write_text("\n".join(notes) + "\n")
    print(f"server release payload: {out}")
    print("\n".join(sums))
    return 0


if __name__ == "__main__":
    sys.exit(main())
