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


IDF = os.path.join(root, ".toolchain", "esp-idf")

# Third-party code linked into the firmware images (LIC-2). License texts are copied verbatim from
# the pinned toolchain; ("header", path) extracts the leading license comment of a source file.
NOTICES = [
    ("ESP-IDF (drivers, system, esp_http_server, esp_eth, nvs, ...)", "Apache-2.0", "all", ("file", "IDF/LICENSE")),
    ("ESP-MQTT", "Apache-2.0", "controller", ("file", "IDF/components/mqtt/esp-mqtt/LICENSE")),
    ("Mbed TLS (used under Apache-2.0 of its dual license)", "Apache-2.0 OR GPL-2.0-or-later", "all",
     ("file", "IDF/components/mbedtls/mbedtls/LICENSE")),
    ("FreeRTOS Kernel", "MIT", "all", ("file", "IDF/components/freertos/FreeRTOS-Kernel/LICENSE.md")),
    ("lwIP", "BSD-3-Clause", "all", ("file", "IDF/components/lwip/lwip/COPYING")),
    ("cJSON 1.7.19", "MIT", "all", ("file", "IDF/components/json/cJSON/LICENSE")),
    ("Lucide icons 1.89.0 (controller panel)", "ISC AND MIT", "controller", ("file", "REPO/third_party/lucide/LICENSE")),
    ("DejaVu Sans Mono (glyph bitmaps of the status display)", "Bitstream-Vera", "all", ("file", "REPO/third_party/dejavu/LICENSE")),
    ("http_parser", "MIT", "controller", ("file", "IDF/components/http_parser/LICENSE.txt")),
    ("TLSF allocator", "BSD-3-Clause", "all", ("bsd3", "IDF/components/heap/tlsf/tlsf.c")),
    ("Xtensa HAL (Cadence)", "MIT", "all", ("header", "IDF/components/xtensa/include/xtensa/hal.h")),
    ("argtable3", "BSD-3-Clause", "commissioning", ("file", "IDF/components/console/argtable3/LICENSE")),
    ("linenoise", "BSD-2-Clause", "commissioning", ("file", "IDF/components/console/linenoise/LICENSE")),
    ("newlib C library", "newlib licenses (BSD-style)", "all", ("file", "TC/newlib/COPYING.NEWLIB")),
    ("GCC runtime (libgcc, libstdc++)", "GPL-3.0 with GCC Runtime Library Exception", "all",
     ("file", "TC/gcc/COPYING.RUNTIME")),
]


BSD3 = """Redistribution and use in source and binary forms, with or without modification, are permitted
provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions
   and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of
   conditions and the following disclaimer in the documentation and/or other materials provided
   with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to
   endorse or promote products derived from this software without specific prior written
   permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
"""


def notice_text(src, tc_licenses):
    kind, path = src
    path = path.replace("IDF/", IDF + "/").replace("TC/", tc_licenses + "/").replace("REPO/", root + "/")
    text = open(path, encoding="utf-8", errors="replace").read()
    if kind == "bsd3":
        # Source carries only an SPDX tag: copyright line from the file + the standard SPDX text.
        cr = [ln.split("SPDX-FileCopyrightText:")[1].strip() for ln in text.splitlines() if "SPDX-FileCopyrightText:" in ln]
        return "Copyright (c) " + "; ".join(cr) + "\n\n" + BSD3
    if kind == "header":
        end = text.find("*/")
        text = text[: end + 2] if end > 0 else text[:4000]
    return text.strip() + "\n"


def write_notices(out_dir, version, tools):
    tc_licenses = os.path.join(root, ".toolchain", "espressif", "tools", "xtensa-esp-elf", tools[-1],
                               "xtensa-esp-elf", "share", "licenses")
    parts = [f"# GardenControl {version} - third-party notices\n\n"
             "The firmware images contain the third-party components below. GardenControl's own code is "
             "not covered by these licenses; it is licensed under Apache-2.0 (LICENSE in the source repository)."
             "\n\n| Component | License | Image |\n|---|---|---|\n"]
    parts += [f"| {n} | {lic} | {img} |\n" for n, lic, img, _ in NOTICES]
    for n, lic, _img, src in NOTICES:
        parts.append(f"\n---\n\n## {n} ({lic})\n\n```\n{notice_text(src, tc_licenses)}```\n")
    with open(os.path.join(out_dir, "THIRD_PARTY_NOTICES.md"), "w") as f:
        f.write("".join(parts))


def main():
    version = open(os.path.join(root, "VERSION")).read().strip()
    builds = [("controller", "build-esp"), ("commissioning", "build-esp-commissioning")]
    out_dir = os.path.join(root, "dist", version)
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir)
    os.makedirs(out_dir)
    commit = git("rev-parse", "HEAD")
    # Dirty = any change to a tracked file, or an untracked file among the build inputs (untracked
    # files elsewhere, e.g. editor/agent work directories, cannot reach the images).
    inputs = ["CMakeLists.txt", "main", "components", "web", "third_party", "partitions.csv", "VERSION",
              "sdkconfig.defaults", "sdkconfig.defaults.commissioning", "scripts"]
    dirty = (git("status", "--porcelain", "--untracked-files=no") not in ("", "unknown")
             or git("status", "--porcelain", "--", *inputs) not in ("", "unknown"))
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
    write_notices(out_dir, version, tools)
    with open(os.path.join(out_dir, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    sums.append(f"{sha256(os.path.join(out_dir, 'manifest.json'))}  manifest.json")
    sums.append(f"{sha256(os.path.join(out_dir, 'THIRD_PARTY_NOTICES.md'))}  THIRD_PARTY_NOTICES.md")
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

Then open the USB console (115200 is irrelevant for USB Serial/JTAG): `python -m esp_idf_monitor --target esp32s3 -p PORT`
(esp-idf-monitor 1.11.0; it reconnects when the native USB re-enumerates on every chip reset, plain terminals do not).
Commands: `info`, `i2c_scan`, `relays`, `all_off`, `relay_pulse <1-8> <ms<=5000> CONFIRM`,
`reset_test <1-8> <restart|restart_raw|panic|wdt> CONFIRM`, `i2c_fault <1-8> <ms<=5000> CONFIRM`, `di [s]`,
`rtc [set <unix>]`, `eth`, `wifi_scan`, `led <r> <g> <b>|off`, `beep [ms] [Hz]`, `reboot`.
Follow docs/HARDWARE_VALIDATION.md (HIL-01..HIL-28; HIL-26, HIL-28 and part of HIL-27 need the controller image).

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
