#!/usr/bin/env python3
"""Maps changed files to CI areas, so that only the affected jobs run (path-based workflow triggering).

Usage: changed_areas.py [--base REV] [--head REV] [--all]
  Without a usable base (new branch, manual run, release) every area is selected.
  Changes to the pipeline itself (.github/, scripts/ci/, setup/test/lint scripts, tool locks) select everything.
Writes `area=true|false` lines to $GITHUB_OUTPUT when set, and always prints them."""
import argparse
import fnmatch
import os
import subprocess
import sys

AREAS = {
    # Portable C++ core, simulator and host tests (unit, ASan/UBSan, TSan, fault simulations).
    "host": ["components/**", "host/**", "simulator/**", "tests/**", "third_party/**", "web/**", "VERSION"],
    # ESP-IDF firmware images (controller + commissioning).
    "firmware": ["main/**", "components/**", "web/**", "third_party/**", "CMakeLists.txt", "partitions.csv",
                 "sdkconfig.defaults*", "VERSION", "scripts/build.sh", "scripts/setup-toolchain.sh",
                 "scripts/idf-env.sh", "scripts/package_dist.py", "scripts/gzip_asset.py",
                 # hw_status is computed from the HIL reports at configure time (ADR-037).
                 "scripts/hil_status.py", "scripts/ci/check_hil_report.py", "docs/hil-reports/*.json"],
    # MQTT end-to-end with the isolated test broker (firmware protocol and/or server side).
    "mqtt": ["components/**", "simulator/**", "tests/integration/**", "tools/mqtt-test/**", "server/backend/**",
             "shared/protocol/**"],
    "server": ["server/backend/**", "server/VERSION", "shared/protocol/**", "tests/integration/test_server_sim.py"],
    "frontend": ["server/frontend/**", "server/backend/gcserver/**"],
    # The server image carries server/VERSION only (ADR-038): a firmware version bump does not publish a new image.
    "docker": ["server/**", "simulator/Dockerfile", "compose*.yaml", ".dockerignore", "scripts/package_server_release.py"],
    "installer": ["installer/**", "scripts/build_installer.py", "scripts/package_release.py"],
    "deps": ["**/requirements*.lock", "**/requirements*.in", "**/package-lock.json", "**/package.json",
             "tools/**", "server/Dockerfile", "simulator/Dockerfile"],
    "python": ["**/*.py", "ruff.toml"],
    "shell": ["**/*.sh"],
    "cpp": ["components/**", "simulator/**", "host/**", ".clang-tidy"],
}
PIPELINE = [".github/**", "scripts/ci/**", "scripts/setup-dev.sh", "scripts/test.sh", "scripts/lint.sh",
            "tools/ci/**", "tools/host/**"]


def match(path: str, patterns: list[str]) -> bool:
    for p in patterns:
        if fnmatch.fnmatchcase(path, p) or (p.startswith("**/") and fnmatch.fnmatchcase(path, p[3:])):
            return True
    return False


def changed(base: str, head: str) -> list[str] | None:
    if not base or set(base) == {"0"}:
        return None
    try:
        subprocess.run(["git", "cat-file", "-e", f"{base}^{{commit}}"], check=True, capture_output=True)
        out = subprocess.run(["git", "diff", "--name-only", f"{base}...{head}"], check=True,
                             capture_output=True, text=True).stdout
    except subprocess.CalledProcessError:
        return None
    return [ln for ln in out.splitlines() if ln]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", default="")
    ap.add_argument("--head", default="HEAD")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    files = None if a.all else changed(a.base, a.head)
    if files is None:
        result = dict.fromkeys(AREAS, True)
        reason = "all areas (no base to compare)"
    elif any(match(f, PIPELINE) for f in files):
        result = dict.fromkeys(AREAS, True)
        reason = "all areas (pipeline changed)"
    else:
        result = {k: any(match(f, pats) for f in files) for k, pats in AREAS.items()}
        reason = f"{len(files)} changed file(s)"
    lines = [f"{k}={'true' if v else 'false'}" for k, v in result.items()]
    print(reason)
    print("\n".join(lines))
    out = os.environ.get("GITHUB_OUTPUT")
    if out:
        with open(out, "a") as f:
            f.write("\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
