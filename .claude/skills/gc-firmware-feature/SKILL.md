---
name: gc-firmware-feature
description: End-to-end checklist for adding or changing GardenControl firmware behaviour, config sections, REST endpoints or hardware peripherals, from core logic through simulator, panel, tests, HIL gate and docs. Use when starting such a change.
---

# Firmware feature, end to end

Read `gc-map` first for paths. CLAUDE.md rules apply: `docs/SAFETY.md` overrides convenience, and nothing touches real outputs without the board.

1. **Design.**
   - Put the logic in `gc_core`: pure, deterministic, driven by monotonic milliseconds, testable on the host.
   - Put platform specifics behind an interface or an `ApiHooks` member.
   - Anything that is not the engine reads state only through `engine.snapshot()` and `EventLog::since(seq)`, and changes it only through `CommandBus`.
   - A choice with lasting consequences gets an ADR. Take the next number from `grep -c '^## ADR-' docs/DECISIONS.md`.
2. **Confirm platform APIs** in `.toolchain/esp-idf/components/<comp>/include` and `examples/` before writing driver code. Add each new `esp_driver_*` to `REQUIRES` in `components/gc_platform/CMakeLists.txt`.
3. **Core and config.** Implement, then follow the "change together" list in `gc-map`. Old configurations without the new section must load with safe defaults.
4. **Tests** in `tests/test_<feature>.cpp`, registered in `tests/CMakeLists.txt`. Useful patterns:
   - a recording fake implementing the new interface;
   - `Engine` plus `FakeClock`, driven with `step(0)` and `clock.advance_ms()`;
   - `gctest::EngineRig(config, true, 512, [](EngineRig&, ApiHooks& h){ ... })` for REST tests with hooks.
5. **Device glue.**
   - Drivers go in `drivers.hpp/.cpp`, tunables in `Kconfig` with defaults taken from the documented sources.
   - Respect the `board_early_init` order: relays are always switched off first.
   - New tasks run at a lower priority than the engine, unless they are part of the safety path.
   - Wire the hooks in `net.cpp` and add diagnostics flags.
   - For a peripheral, add a bench command in `commissioning.cpp`.
6. **Simulator.**
   - Add the same hooks in `simulator/main.cpp`, clearly marked as simulated.
   - Join any new thread on both exit paths.
   - Prove the behaviour over REST: `.claude/skills/gc-firmware-feature/sim.sh up <port> <empty-dir>`, then `. <dir>/env` and `curl -H "Authorization: Bearer $TOKEN" "$BASE/..."`. Finish with `sim.sh down <dir>`.
7. **Panel `web/`.**
   - Add the dashboard, config and system pieces, with PL and EN keys in `web/i18n.js`.
   - Parity check (`test.sh` only runs `node --check`): `node -e "const g={};new Function('window',require('fs').readFileSync('web/i18n.js','utf8'))(g);const d=Object.values(g).find(v=>v&&v.pl&&v.en);const a=Object.keys(d.pl),b=Object.keys(d.en);console.log(a.filter(k=>!(k in d.en)),b.filter(k=>!(k in d.pl)))"`. It must print two empty lists.
8. **Hardware gate** (only for a peripheral or board behaviour):
   - add a row to the tables in `docs/HARDWARE_VALIDATION.md`;
   - add a `HIL-NN` row after the last one;
   - add the ID to `SINCE` in `scripts/ci/check_hil_report.py`, then confirm `checklist_drift()` returns `[]`;
   - update the required ranges in `docs/hil-reports/README.md` and `docs/CI_CD.md`;
   - add the bench commands to the table in `docs/FIRST_FLASH.md`.
9. **Docs.** Update each of these or note that it does not apply:
   - **every new piece of hardware** (owner's rule): its own guide `docs/<DEVICE>.md` in Polish with a wiring picture, an electrical schematic, parts, step-by-step wiring, first power-up checks, panel screenshots from the simulator and troubleshooting. Models: `docs/FLOW_METER.md`, `docs/OLED.md`. Draw with `scripts/gen_wiring_images.py` (`board()` and `relays()` in `scripts/svgdraw.py` have the terminals in the printed order) and look at every picture in a browser. Say which wiring was tried on the board. Add the device to `overview()` and a chapter to `docs/WIRING.md`. If the way the system behaves changes, update the picture in `scripts/gen_concept_images.py` (`docs/HOW_IT_WORKS.md`). Link the guide from `docs/README.md`, `README.md` and `docs/HARDWARE.md`;
   - `docs/API.md` (fields, endpoints, config);
   - `SAFETY.md`, if the behaviour is visible on the safety side;
   - `ARCHITECTURE.md`, if tasks or flow change;
   - `DECISIONS.md`, `REQUIREMENTS.md` (P0/P1 status), `ROADMAP.md`, `TESTING.md`;
   - the feature list in `README.md`;
   - `CHANGELOG.md` `[Unreleased]`;
   - a new session in `docs/STATUS.md`: scope, test numbers, image sizes, and what is not verified on hardware.
10. **Verify and commit.** Run `gc-verify` until `ALL CHECKS PASSED` with `firmware` `warnings: 0`. Commit, rebuild for a clean `dist/`, then use `gc-ship`.

**Done when** every step is either done or explicitly marked N/A in the final report, and hardware-dependent claims are labelled UNVERIFIED_HARDWARE.
