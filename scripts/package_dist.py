#!/usr/bin/env python3
"""Collects firmware build outputs into dist/<version>/ with a flash manifest, SHA256 sums and
flashing instructions. Reads addresses from the IDF-generated flasher_args.json (never hard-coded).
Does NOT flash anything."""
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def git(*args):
    try:
        return subprocess.check_output(["git", "-C", root, *args], text=True).strip()
    except Exception:
        return "unknown"


def main():
    version = open(os.path.join(root, "VERSION")).read().strip()
    builds = [("controller", "build-esp"), ("commissioning", "build-esp-commissioning")]
    out_dir = os.path.join(root, "dist", version)
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir)
    os.makedirs(out_dir)
    commit = git("rev-parse", "HEAD")
    dirty = git("status", "--porcelain") not in ("", "unknown")
    idf_commit = subprocess.check_output(["git", "-C", os.path.join(root, ".toolchain", "esp-idf"), "rev-parse", "HEAD"], text=True).strip()
    tools = sorted(os.listdir(os.path.join(root, ".toolchain", "espressif", "tools", "xtensa-esp-elf")))
    manifest = {
        "product": "GardenControl",
        "version": version,
        "status": "UNVERIFIED_HARDWARE",
        "target": "esp32s3",
        "board": "Waveshare ESP32-S3-ETH-8DI-8RO (no PoE) - pin map unverified on hardware",
        "git_commit": commit,
        "git_dirty": dirty,
        "built_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "toolchain": {"esp_idf": "v5.5.6", "esp_idf_commit": idf_commit, "xtensa_esp_elf": tools},
        "images": {},
    }
    sums = []
    for name, bdir in builds:
        bpath = os.path.join(root, bdir)
        fa = json.load(open(os.path.join(bpath, "flasher_args.json")))
        img_dir = os.path.join(out_dir, name)
        os.makedirs(img_dir)
        files = {}
        for addr, rel in sorted(fa["flash_files"].items(), key=lambda kv: int(kv[0], 16)):
            src = os.path.join(bpath, rel)
            dst_name = os.path.basename(rel)
            if dst_name == "gardencontrol.bin":
                dst_name = f"gardencontrol-{name}-{version}.bin"
            dst = os.path.join(img_dir, dst_name)
            shutil.copy2(src, dst)
            digest = sha256(dst)
            files[addr] = {"file": f"{name}/{dst_name}", "sha256": digest, "size": os.path.getsize(dst)}
            sums.append(f"{digest}  {name}/{dst_name}")
        shutil.copy2(os.path.join(bpath, "flasher_args.json"), os.path.join(img_dir, "flasher_args.json"))
        shutil.copy2(os.path.join(bpath, "gardencontrol.elf"), os.path.join(img_dir, f"gardencontrol-{name}-{version}.elf"))
        sums.append(f"{sha256(os.path.join(img_dir, f'gardencontrol-{name}-{version}.elf'))}  {name}/gardencontrol-{name}-{version}.elf")
        manifest["images"][name] = {
            "flash_settings": fa["flash_settings"],
            "chip": fa["extra_esptool_args"]["chip"],
            "flash_files": files,
            "sdkconfig_sha256": sha256(os.path.join(bpath, "sdkconfig")),
        }
        shutil.copy2(os.path.join(bpath, "sdkconfig"), os.path.join(img_dir, "sdkconfig"))
    with open(os.path.join(out_dir, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    sums.append(f"{sha256(os.path.join(out_dir, 'manifest.json'))}  manifest.json")
    with open(os.path.join(out_dir, "SHA256SUMS"), "w") as f:
        f.write("\n".join(sums) + "\n")

    def cmd(name):
        img = manifest["images"][name]
        fs = img["flash_settings"]
        parts = " ".join(f"{a} {v['file']}" for a, v in img["flash_files"].items())
        return (f"python -m esptool --chip esp32s3 -p PORT -b 460800 --before default_reset --after hard_reset "
                f"write_flash --flash_mode {fs['flash_mode']} --flash_size {fs['flash_size']} --flash_freq {fs['flash_freq']} {parts}")

    with open(os.path.join(out_dir, "FLASHING.md"), "w") as f:
        f.write(f"""# GardenControl {version} — flashing (UNVERIFIED_HARDWARE)

**Do not flash before the board is on the bench with NO valves / loads connected to the relays.**
These images were built and host-tested only; no hardware validation has been performed.

Verify checksums first (in this directory):

    sha256sum -c SHA256SUMS

The commands below use the esptool bundled with ESP-IDF v5.5 (`write_flash`); newer esptool releases spell it
`write-flash` - check `python -m esptool --help` first. Replace PORT with the board's USB port
(Linux: `ls -l /dev/serial/by-id/`).

Toolchain: ESP-IDF v5.5.6 ({idf_commit}), xtensa-esp-elf {', '.join(tools)}. Git commit: {commit}{' (dirty tree)' if dirty else ''}.

## 1. Commissioning image (first, for bench tests — always disarmed)

    {cmd('commissioning')}

Then open the USB console (115200 is irrelevant for USB Serial/JTAG): `idf.py -p PORT monitor` or any serial terminal.
Commands: `info`, `i2c_scan`, `relays`, `all_off`, `relay_pulse <1-8> <ms<=5000> CONFIRM`,
`reset_test <1-8> <restart|panic|wdt> CONFIRM`, `di [s]`, `rtc [set <unix>]`, `eth`, `reboot`.
Follow docs/HARDWARE_VALIDATION.md (HIL-01..HIL-20).

## 2. Controller image (only after the hardware gate in docs/HARDWARE_VALIDATION.md passed)

    {cmd('controller')}

On first boot the USB console prints `SETUP CODE: XXXXX-XXXXX` (valid 30 min). Open http://<device-ip>/
and set the admin password. The controller always boots DISARMED.

Both images use the same partition table (16 MB, two OTA slots). Flash addresses come from the IDF build
(`flasher_args.json` copied next to each image). Erasing NVS (`erase_flash`) deletes configuration and the
admin password.
""")
    print(f"dist written: {out_dir}")
    print(open(os.path.join(out_dir, "SHA256SUMS")).read())


if __name__ == "__main__":
    sys.exit(main())
