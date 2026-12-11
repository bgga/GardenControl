#!/usr/bin/env python3
"""Gate for marking a release stable: validates a hardware-in-the-loop report against the release.

Usage: check_hil_report.py --tag v0.2.0 --report docs/hil-reports/0.2.0.json --sums <release SHA256SUMS>
Requires: result PASS, every HIL-01..HIL-20 test PASS (plus any other listed test PASS), the tested
controller and commissioning application images identical (SHA-256) to the release assets, tester and date.
Format: docs/hil-reports/README.md."""
import argparse
import json
import pathlib
import re
import sys

REQUIRED = [f"HIL-{i:02d}" for i in range(1, 21)]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--report", required=True, type=pathlib.Path)
    ap.add_argument("--sums", required=True, type=pathlib.Path)
    a = ap.parse_args()
    m = re.match(r"^v(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)$", a.tag)
    if not m:
        print(f"ERROR: not a version tag: {a.tag}")
        return 1
    version = m.group(1)
    errors = []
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
    for t in REQUIRED:
        if tests.get(t) != "PASS":
            errors.append(f"{t}: {tests.get(t, 'missing')}")
    for t, res in tests.items():
        if t not in REQUIRED and res != "PASS":
            errors.append(f"{t}: {res}")
    for image in ("controller", "commissioning"):
        asset = f"gardencontrol-{image}-{version}.bin"
        want = sums.get(asset)
        got = r.get(f"{image}_app_sha256")
        if not want:
            errors.append(f"release has no {asset}")
        elif got != want:
            errors.append(f"{image}: tested image {got} != release asset {want}")
    if errors:
        print("HIL gate FAILED:")
        for e in errors:
            print("  -", e)
        return 1
    print(f"HIL gate passed for {a.tag}: {len(tests)} tests PASS, images match the release")
    return 0


if __name__ == "__main__":
    sys.exit(main())
