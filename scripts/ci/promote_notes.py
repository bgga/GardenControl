#!/usr/bin/env python3
"""Rewrite the notes of a pre-release that passed the HIL gate (used by promote-release.yml).

release.yml publishes every release as a pre-release titled "... (UNVERIFIED_HARDWARE)" with a warning paragraph.
After promotion that header is wrong: replace it with a "hardware-validated" header that links the HIL report and
lists the accepted limitations from it. The rest of the notes (hashes, toolchain, image digest) is kept as is.

  promote_notes.py --version 0.4.0 --report docs/hil-reports/0.4.0.json --repo owner/name < old.md > new.md
"""
from __future__ import annotations

import argparse
import json
import pathlib
import sys

WARNING_START = "> **Pre-release, not hardware-validated.**"


def rewrite(body: str, version: str, report: dict, repo: str) -> str:
    lines = body.splitlines()
    # Drop the old title line and the warning paragraph (everything up to the first blank line after it).
    if lines and lines[0].startswith("## GardenControl"):
        lines = lines[1:]
    while lines and not lines[0].strip():
        lines = lines[1:]
    if lines and lines[0].startswith(WARNING_START):
        while lines and lines[0].strip():
            lines = lines[1:]
        while lines and not lines[0].strip():
            lines = lines[1:]

    url = f"https://github.com/{repo}/blob/master/docs/hil-reports/{version}.json"
    head = [
        f"## GardenControl {version} — hardware-validated (stable)",
        "",
        f"> **Promoted to stable after hardware validation** (HIL report [`docs/hil-reports/{version}.json`]({url}),"
        " evidence in `docs/HARDWARE_VALIDATION.md`). These exact images were flashed and checked on the board.",
    ]
    accepted = sorted(k for k, v in report.get("tests", {}).items() if v == "ACCEPTED")
    if accepted:
        head += [
            ">",
            f"> **Accepted limitations:** {', '.join(accepted)} (see the report and `docs/DECISIONS.md`)."
            " Install an independent cut-off of the valve power supply before connecting solenoid valves"
            " (`docs/SAFETY.md`).",
        ]
    head += [
        ">",
        "> The firmware binary was built before validation, so the device itself still reports"
        " `hw_status: UNVERIFIED_HARDWARE`.",
        "",
    ]
    return "\n".join(head + lines) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", required=True)
    ap.add_argument("--report", required=True, type=pathlib.Path)
    ap.add_argument("--repo", required=True)
    a = ap.parse_args()
    report = json.loads(a.report.read_text(encoding="utf-8"))
    sys.stdout.write(rewrite(sys.stdin.read(), a.version, report, a.repo))
    return 0


if __name__ == "__main__":
    sys.exit(main())
