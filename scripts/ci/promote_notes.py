#!/usr/bin/env python3
"""Rewrite the notes of a pre-release that passed the HIL gate (used by promote-release.yml).

release.yml publishes every release as a pre-release titled "... (UNVERIFIED_HARDWARE)" with a warning paragraph.
After promotion that header is wrong: replace it with a "hardware-validated" header that links the HIL report and
lists the accepted limitations from it. It states which release images were run on the board only from the report's
optional `board_checked_images` list; without it the header makes no such claim. The rest of the notes (hashes,
toolchain, image digest) is kept as is.

  promote_notes.py --version 0.4.0 --report docs/hil-reports/0.4.0.json --repo owner/name < old.md > new.md
"""
from __future__ import annotations

import argparse
import json
import pathlib
import sys

WARNING_START = "> **Pre-release, not hardware-validated.**"
IMAGES = ("controller", "commissioning")


def board_check_sentence(report: dict) -> str:
    """What the report says about running the release images on the board (never more than it says)."""
    checked = report.get("board_checked_images")
    if not isinstance(checked, list) or not checked:
        return "What was run on the board is described in the report."
    checked = [i for i in IMAGES if i in checked]
    skipped = [i for i in IMAGES if i not in checked]
    if not skipped:
        return "These exact images were flashed and checked on the board."
    done = " and ".join(checked)
    left = " and ".join(skipped)
    return (f"The {done} image{'s were' if len(checked) > 1 else ' was'} flashed and checked on the board; the {left}"
            f" image{'s were' if len(skipped) > 1 else ' was'} not run on the board for this release"
            " (see the report notes).")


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
        f"## GardenControl Firmware {version} — hardware-validated (stable)",
        "",
        f"> **Promoted to stable after hardware validation** (HIL report [`docs/hil-reports/{version}.json`]({url}),"
        f" evidence in `docs/HARDWARE_VALIDATION.md`). {board_check_sentence(report)}",
    ]
    accepted = sorted(k for k, v in report.get("tests", {}).items() if v == "ACCEPTED")
    if accepted:
        head += [
            ">",
            f"> **Accepted limitations:** {', '.join(accepted)} (see the report and `docs/DECISIONS.md`)."
            " Install an independent cut-off of the valve power supply before connecting solenoid valves"
            " (`docs/SAFETY.md`).",
        ]
    head += [""]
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
