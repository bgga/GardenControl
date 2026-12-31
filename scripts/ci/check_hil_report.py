#!/usr/bin/env python3
"""Gate for marking a release stable: validates a hardware-in-the-loop report against the release.

Usage: check_hil_report.py --tag v0.2.0 --report docs/hil-reports/0.2.0.json --sums <release SHA256SUMS>
                           [--assets <dir with the downloaded release assets>]
Requires: result PASS; every test required for the version PASS (HIL-01..HIL-20; from 0.3.0 also HIL-21..HIL-25;
from 0.4.0 also HIL-26 and HIL-27, while HIL-13 / Modbus is out of the stable scope and the released sdkconfig must
not enable it, nor the bench fault injection of ADR-036); an accepted hardware limitation (HIL-04, ADR-035) may be ACCEPTED instead of PASS; any other listed
test PASS; the tested controller and commissioning application images identical (SHA-256) to the release assets;
tester and date; the optional board_checked_images (which release images were run on the board, for the release
notes) a non-empty list of controller/commissioning. With --assets, every downloaded asset must match SHA256SUMS
and the application images inside the firmware zip must be the tested ones.
Format: docs/hil-reports/README.md."""
import argparse
import hashlib
import json
import pathlib
import re
import sys
import zipfile

BASE = [f"HIL-{i:02d}" for i in range(1, 21)]
# Tests that apply from a firmware version on (audit A-3): proto 1, API tokens, server load; status LED and buzzer.
SINCE = {
    (0, 3, 0): ["HIL-21", "HIL-22", "HIL-23", "HIL-24", "HIL-25"],
    (0, 4, 0): ["HIL-26", "HIL-27"],
    # ADR-040: re-arm and resume after a power loss; ADR-041/042: quick test, Cycle & Soak; ADR-043: usage counters;
    # ADR-045: arm button and mode colours; ADR-046: firmware update with MQTT connected
    (0, 5, 0): ["HIL-28", "HIL-29", "HIL-30", "HIL-31", "HIL-32", "HIL-33"],
    # ADR-052: RS485 bus (read-only), module search and readings with the analog input module
    # ADR-053: rain ends a running scheduled program; ADR-054: pressure sensor on the analog input module;
    # ADR-057: any linear 4-20 mA transmitter, its alarms and Home Assistant entities;
    # ADR-059: trial start of a new version and the way back to the previous one;
    # ADR-061: status display on its own I2C bus, faults of its cable during watering
    (0, 6, 0): ["HIL-34", "HIL-35", "HIL-36", "HIL-37", "HIL-38", "HIL-39"],
    # ADR-063: pulse flow meter on a digital input, a dry test: its accuracy needs water in the pipe
    (0, 7, 0): ["HIL-40"],
}
# Owner decision 2026-12-13 (ADR-035): relay modules on Modbus RTU are outside the stable scope from 0.4.0. Release images are built
# without CONFIG_GC_MODBUS_ENABLE, which the gate checks in the released sdkconfig.
NOT_REQUIRED_SINCE = {(0, 4, 0): ["HIL-13"]}
# Owner decision 2026-12-13 (ADR-035): documented hardware limitations, accepted with the stated condition.
# The report marks them ACCEPTED instead of PASS; any other value fails the gate.
ACCEPTED = {"HIL-04": "ADR-031/ADR-035: relay stays on in ROM download mode; independent valve power cut-off required"}
CHECKLIST = pathlib.Path(__file__).resolve().parents[2] / "docs" / "HARDWARE_VALIDATION.md"


def required_tests(version: str) -> list[str]:
    v = tuple(int(x) for x in version.split("-", 1)[0].split("."))
    req = list(BASE)
    for since, ids in sorted(SINCE.items()):
        if v >= since:
            req += ids
    for since, ids in NOT_REQUIRED_SINCE.items():
        if v >= since:
            req = [t for t in req if t not in ids]
    return req


def passed(test: str, result) -> bool:
    return result == "PASS" or (test in ACCEPTED and result == "ACCEPTED")


def checklist_drift() -> list[str]:
    """Every HIL row of the checklist must be required for some version, or the gate silently skips it."""
    if not CHECKLIST.is_file():
        return []
    rows = set(re.findall(r"^\| (HIL-\d\d) \|", CHECKLIST.read_text(encoding="utf-8"), re.M))
    known = set(BASE).union(*SINCE.values())
    return [f"{t} is in {CHECKLIST.name} but not required by this gate" for t in sorted(rows - known)]


def sha256(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--report", required=True, type=pathlib.Path)
    ap.add_argument("--sums", required=True, type=pathlib.Path)
    ap.add_argument("--assets", type=pathlib.Path)
    a = ap.parse_args()
    m = re.match(r"^v(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)$", a.tag)
    if not m:
        print(f"ERROR: not a version tag: {a.tag}")
        return 1
    version = m.group(1)
    errors = checklist_drift()
    required = required_tests(version)
    if not a.report.is_file():
        print(f"ERROR: no HIL report at {a.report} - the release stays a pre-release")
        return 1
    r = json.loads(a.report.read_text())
    sums = {}
    for line in a.sums.read_text().splitlines():
        digest, name = line.split(None, 1)
        sums[name.strip()] = digest
    if r.get("version") != version:
        errors.append(f"report version {r.get('version')} != {version}")
    if r.get("result") != "PASS":
        errors.append(f"result is {r.get('result')!r}, not PASS")
    for field in ("tester", "date", "board"):
        if not str(r.get(field, "")).strip():
            errors.append(f"missing {field}")
    tests = r.get("tests", {})
    for t in required:
        if not passed(t, tests.get(t)):
            errors.append(f"{t}: {tests.get(t, 'missing')}")
    for t, res in tests.items():
        if t not in required and not passed(t, res):
            errors.append(f"{t}: {res}")
    checked = r.get("board_checked_images")
    if checked is not None and (not isinstance(checked, list) or not checked
                                or any(i not in ("controller", "commissioning") for i in checked)):
        errors.append(f"board_checked_images must be a non-empty list of controller/commissioning, not {checked!r}")
    for image in ("controller", "commissioning"):
        asset = f"gardencontrol-{image}-{version}.bin"
        want = sums.get(asset)
        got = r.get(f"{image}_app_sha256")
        if not want:
            errors.append(f"release has no {asset}")
        elif got != want:
            errors.append(f"{image}: tested image {got} != release asset {want}")
    if a.assets is not None:
        errors += check_assets(a.assets, sums, version, r)
        errors += check_sdkconfig(a.assets, version, modbus_allowed="HIL-13" in required or tests.get("HIL-13") == "PASS")
    if errors:
        print("HIL gate FAILED:")
        for e in errors:
            print("  -", e)
        return 1
    accepted = sorted(t for t, res in tests.items() if res == "ACCEPTED")
    print(f"HIL gate passed for {a.tag}: {len(tests)} tests PASS"
          + (f" (accepted limitations: {', '.join(accepted)})" if accepted else "") + ", images match the release")
    return 0


def check_assets(d: pathlib.Path, sums: dict[str, str], version: str, report: dict) -> list[str]:
    """The release files themselves, not only their checksum list (audit A-4)."""
    errors = []
    for name, digest in sums.items():
        f = d / name
        if not f.is_file():
            errors.append(f"asset {name} not downloaded")
        elif sha256(f) != digest:
            errors.append(f"asset {name} does not match SHA256SUMS")
    z = d / f"gardencontrol-firmware-{version}.zip"
    if not z.is_file():
        return errors + [f"release has no {z.name}"]
    with zipfile.ZipFile(z) as zf:
        for image in ("controller", "commissioning"):
            member = f"gardencontrol-firmware-{version}/{image}/gardencontrol-{image}-{version}.bin"
            try:
                got = hashlib.sha256(zf.read(member)).hexdigest()
            except KeyError:
                errors.append(f"{z.name} has no {member}")
                continue
            if got != report.get(f"{image}_app_sha256"):
                errors.append(f"{z.name}: {image} image is not the tested one")
    return errors


def check_sdkconfig(d: pathlib.Path, version: str, modbus_allowed: bool) -> list[str]:
    """Released images never carry the bench fault injection (ADR-036); without HIL-13 they must not contain the
    Modbus task either (ADR-035)."""
    z = d / f"gardencontrol-firmware-{version}.zip"
    if not z.is_file():
        return []  # reported by check_assets
    errors = []
    with zipfile.ZipFile(z) as zf:
        for image in ("controller", "commissioning"):
            member = f"gardencontrol-firmware-{version}/{image}/sdkconfig"
            try:
                cfg = zf.read(member).decode("utf-8", "replace")
            except KeyError:
                errors.append(f"{z.name} has no {member}")
                continue
            if re.search(r"^CONFIG_GC_BENCH_FAULT_INJECT=y$", cfg, re.M):
                errors.append(f"{image}: bench test image (CONFIG_GC_BENCH_FAULT_INJECT) in a release")
            if not modbus_allowed and re.search(r"^CONFIG_GC_MODBUS_ENABLE=y$", cfg, re.M):
                errors.append(f"{image}: built with Modbus, but HIL-13 is not PASS")
    return errors


if __name__ == "__main__":
    sys.exit(main())
