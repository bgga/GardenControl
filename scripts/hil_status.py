#!/usr/bin/env python3
"""Prints the HIL report version that validates the board for a firmware build, or nothing (ADR-037).

  hil_status.py <firmware version>      e.g. 0.4.1-rc.1 -> "0.4.0", 0.5.0 -> "0.5.0-rc.7"

Called by the top-level CMakeLists.txt at configure time. A build reports hw_status HIL_VALIDATED when
docs/hil-reports/ holds a report with result PASS for a version not newer than the build (prerelease suffix ignored)
that covers every HIL test the stable gate requires for the build version (scripts/ci/check_hil_report.py). New tests
added for a later version therefore bring a build back to UNVERIFIED_HARDWARE until they pass. A report of a release
candidate counts too (ADR-051): the stable image is built before its own report can exist. The newest qualifying report
wins; for the same version the final one beats its candidates. The report describes the board, not the image: a release
is still a pre-release until its own report passes the Promote gate.
"""
from __future__ import annotations

import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "ci"))
from check_hil_report import passed, required_tests  # noqa: E402

SEMVER = re.compile(r"(\d+)\.(\d+)\.(\d+)")


def base(version: str) -> tuple[int, int, int] | None:
    m = SEMVER.fullmatch(version.split("-", 1)[0].strip())
    return (int(m[1]), int(m[2]), int(m[3])) if m else None


def age_key(version: str) -> tuple:
    """Sort key of a report version: 0.4.1 < 0.5.0-rc.7 < 0.5.0-rc.10 < 0.5.0."""
    _, _, suffix = version.partition("-")
    return base(version), not suffix, [int(n) for n in re.findall(r"\d+", suffix)]


def validated_by(build_version: str, reports_dir: pathlib.Path) -> str:
    b = base(build_version)
    if b is None:
        return ""
    need = required_tests(build_version)
    best = ""
    for p in sorted(reports_dir.glob("*.json")):
        try:
            r = json.loads(p.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        v = str(r.get("version", ""))
        rv = base(v)
        if r.get("result") != "PASS" or rv is None or rv > b:
            continue
        tests = r.get("tests") if isinstance(r.get("tests"), dict) else {}
        if not all(passed(t, tests.get(t)) for t in need):
            continue
        if not best or age_key(v) > age_key(best):
            best = v
    return best


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    print(validated_by(sys.argv[1], ROOT / "docs" / "hil-reports"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
