---
name: gc-verify
description: Runs the GardenControl checks that match what changed (tests, lint, UI build, ESP32 build) and prints only summary lines. Use after editing and before committing.
---

# Verify by changed area

The planner reuses the CI mapping (`scripts/ci/changed_areas.py`). It looks at commits since `origin/master` plus uncommitted and untracked files, so the result matches what CI will run.

1. Plan: `python3 .claude/skills/gc-verify/checks.py`. It prints the changed-file count and the commands. Add `--base <rev>` for another base. Add `--quick` to skip the ASan/TSan builds while iterating; CI still runs them.
2. Run: the same command with `--run`. When the plan contains `firmware` (5–10 min) or the full `asan`/`tsan` stages, use `run_in_background`. Each check prints `### <name>: PASS|FAIL`, its summary lines and the path of its full log.
3. On `FAIL`: read the printed tail first. Open the full log only with `grep -n` or `tail`, never whole.

**Done when** the last line reads `ALL CHECKS PASSED`, `firmware` reports `warnings: 0`, and no test count is lower than in the latest `docs/STATUS.md` session.

## Notes

- `scripts/build.sh` refreshes `dist/<version>/`. Rebuild **after** committing so the manifest has `git_dirty: false`.
- `GC_TEST_STRICT=1` (set by the planner, as in CI) turns a missing prerequisite into a failure. If a venv or `node_modules` is missing, run `scripts/setup-dev.sh`.
- A server UI change also runs `npm run build` and `scripts/ci/check_ui_csp.py`, because the Vite dev server has no CSP and does not show violations.
- To prove behaviour in the simulator over REST, see `gc-firmware-feature` (`sim.sh`). For visual checks, see `gc-ui-check`.
