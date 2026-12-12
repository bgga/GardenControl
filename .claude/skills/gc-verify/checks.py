#!/usr/bin/env python3
"""Plans and runs the GardenControl checks that match the changed files, printing only summary lines.

Usage: checks.py [--base REV] [--quick] [--run]
  Changed files = commits since --base (default origin/master) + uncommitted + untracked files.
  Areas come from scripts/ci/changed_areas.py (the same mapping CI uses). Without --run it prints the plan.
  --quick  skip the ASan/TSan builds (CI still runs them)
  --run    run the plan; full logs go to a temp dir, the output keeps only summary lines (+ the tail on failure).
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SUMMARY = re.compile(
    r"^== |test cases|RESULT:|\d+ passed|Tests +\d+|Test Files|ALL HOST TESTS|LINT PASSED|check_ui_csp|"
    r"FAIL|Error|error:|warning:|exit=|built in|Project build complete|bytes \(|\.bin binary size",
    re.I)


def git(*args: str) -> list[str]:
    r = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True)
    return [ln for ln in r.stdout.splitlines() if ln] if r.returncode == 0 else []


def changed_files(base: str) -> list[str]:
    files = set(git("diff", "--name-only", f"{base}...HEAD"))
    files |= set(git("diff", "--name-only", "HEAD"))
    files |= set(git("ls-files", "--others", "--exclude-standard"))
    return sorted(files)


def load_areas():
    spec = importlib.util.spec_from_file_location("changed_areas", ROOT / "scripts/ci/changed_areas.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.AREAS, mod.PIPELINE, mod.match


def plan(files: list[str], quick: bool) -> list[tuple[str, str]]:
    areas_map, pipeline, match = load_areas()
    everything = any(match(f, pipeline) for f in files)
    areas = set(areas_map) if everything else {a for a, p in areas_map.items() if any(match(f, p) for f in files)}
    stages: list[str] = []
    if "host" in areas:
        stages += ["unit"] + ([] if quick else ["asan", "tsan"]) + ["js", "fault"]
    if "mqtt" in areas:
        stages.append("mqtt")
    if "server" in areas:
        stages += ["server", "server-e2e"]
    if "frontend" in areas:
        stages.append("frontend")
    lint = []
    if "python" in areas:
        lint.append("python")
    if "shell" in areas:
        lint.append("shell")
    if "cpp" in areas:
        lint.append("cpp")
    if everything or any(f.startswith(".github/") for f in files):
        lint.append("workflows")
    if everything or any(f.startswith("compose") for f in files):
        lint.append("compose")
    if everything or any(f.endswith(".md") for f in files):
        lint.append("docs")
    cmds: list[tuple[str, str]] = []
    if stages:
        cmds.append(("tests", f"GC_TEST_STRICT=1 scripts/test.sh --only {','.join(dict.fromkeys(stages))}"))
    if lint:
        cmds.append(("lint", f"scripts/lint.sh --only {','.join(dict.fromkeys(lint))}"))
    if "frontend" in areas:
        cmds.append(("ui-build", "cd server/frontend && npm run --silent build && cd ../.. && "
                                 "python3 scripts/ci/check_ui_csp.py server/frontend/dist"))
    if "firmware" in areas:
        cmds.append(("firmware", "scripts/build.sh"))
    return cmds


def run(cmds: list[tuple[str, str]]) -> int:
    logdir = Path(tempfile.mkdtemp(prefix="gc-checks-"))
    env = dict(os.environ, PATH=f"{ROOT / '.venv/bin'}:{os.environ.get('PATH', '')}")
    failed = 0
    for name, cmd in cmds:
        log = logdir / f"{name}.log"
        t0 = time.time()
        with open(log, "w") as fh:
            rc = subprocess.run(cmd, shell=True, cwd=ROOT, env=env, stdout=fh, stderr=subprocess.STDOUT).returncode
        lines = log.read_text(errors="replace").splitlines()
        keep = [ln for ln in lines if SUMMARY.search(ln) and not ln.startswith("[ OK ]")]
        if name == "firmware":
            keep = [ln for ln in keep if "warning:" not in ln] + [f"warnings: {sum('warning:' in ln for ln in lines)}"]
        status = "PASS" if rc == 0 else f"FAIL (exit {rc})"
        print(f"### {name}: {status} in {time.time() - t0:.0f}s  log: {log}")
        for ln in keep[-25:]:
            print("   ", ln[:200])
        if rc != 0:
            failed += 1
            print("    --- tail ---")
            for ln in lines[-30:]:
                print("   ", ln[:200])
    print("ALL CHECKS PASSED" if not failed else f"{failed} CHECK(S) FAILED")
    return 1 if failed else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", default="origin/master")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--run", action="store_true")
    a = ap.parse_args()
    files = changed_files(a.base)
    cmds = plan(files, a.quick)
    print(f"changed files: {len(files)}" + (f" (e.g. {', '.join(files[:6])})" if files else ""))
    if not cmds:
        print("nothing to check for these files")
        return 0
    for name, cmd in cmds:
        print(f"  {name}: {cmd}")
    return run(cmds) if a.run else 0


if __name__ == "__main__":
    sys.exit(main())
