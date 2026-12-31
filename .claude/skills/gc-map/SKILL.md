---
name: gc-map
description: GardenControl repo map - which directory owns what, which files change together, and repo gotchas. Read before exploring or editing this repo.
---

# GardenControl map

Use this instead of exploring. Open a file only when you are about to change it.

## Ownership

| Path | Owns |
|---|---|
| `components/gc_core/` | Portable C++17 core, no ESP-IDF (`include/gc/*.hpp`, `src/*.cpp`). The same code runs in firmware, simulator and tests. |
| `…/src/controller.cpp` | Single owner of irrigation state (ADR-004). Changed only through `CommandBus` / `stop_all`. |
| `…/src/engine.cpp` | Owner-thread loop. Publishes `StatusSnapshot` on change and at least once per second. Other threads read `engine.snapshot()` and `EventLog::since(seq)`. |
| `…/src/config.cpp` | `Config` model: `config_from_json`, `validate_config`, `config_to_json`. A missing section means defaults. |
| `…/src/api.cpp` | REST router shared by device and simulator. Platform features enter through `ApiHooks` (`api.hpp`). `kSessionOnlySections` lists the config sections an API token may not change. |
| `…/src/events.cpp`, `signals.cpp`, `status_json.cpp`, `mqtt_bridge.cpp`, `auth.cpp`, `scheduler.cpp`, `safe_outputs.cpp` | Event log and alarms, LED/buzzer planner, JSON views, MQTT, sessions and tokens, schedule, output supervision. |
| `components/gc_core/host/gc/fake_*.hpp` | `FakeClock`, `FakeOutputDriver`, `FakeInputDriver` for tests and the simulator. |
| `components/gc_platform/` | ESP-IDF glue. `board.cpp`: `board_early_init` order is buzzer low → relays off → LED off → NVS. `drivers.cpp`: TCA9554, DI, RTC, `SignalHw`. `controller_app.cpp`: task start. `net.cpp`: HTTP and the device `ApiHooks`. `commissioning.cpp`: bench console. `Kconfig`: pins and tunables. |
| `simulator/main.cpp` | Host simulator: same core plus `ApiHooks` and its own threads (join them on both exit paths). |
| `web/` | Controller panel (vanilla JS, `i18n.js` PL/EN), gzipped into the firmware image. |
| `tests/` | `gc_tests` (`testing.hpp` macros, `rig.hpp` `base_config()`, `engine_rig.hpp` API rig with hooks). `integration/*.py`: fault simulation, MQTT E2E, server E2E. |
| `server/backend/gcserver/` | FastAPI server; `manager.py` talks to controllers over REST and MQTT. |
| `server/frontend/` | React/TS/Tailwind PWA. Rules in `DESIGN.md`. `lib/i18n.ts` has a PL/EN parity test. |
| `shared/protocol/` | JSON schemas for MQTT messages. |
| `docs/` | Polish docs. `STATUS.md` is the per-session log, `DECISIONS.md` holds ADR-NNN, `HARDWARE_VALIDATION.md` the HIL checklist (kept in sync with `scripts/ci/check_hil_report.py` `SINCE`). |
| `scripts/` | `test.sh`, `lint.sh`, `build.sh` (builds, never flashes), `run-server.sh`, `run-simulator.sh`, `mqtt-test-broker.sh`, `setup-dev.sh`. `svgdraw.py` with `gen_wiring_images.py` and `gen_concept_images.py`: drawings for `docs/WIRING.md`, `docs/FLOW_METER.md`, `docs/HOW_IT_WORKS.md`. `ci/`: `changed_areas.py`, `check_hil_report.py`, `check_ui_csp.py`, `check_md_links.py`. |
| `.toolchain/esp-idf/` | Pinned ESP-IDF v5.5.6. Grep `components/<comp>/include` and `examples/` to confirm an API before using it. |
| `dist/<version>/` | Local build artefacts (ignored by git). The manifest records `git_commit` and `git_dirty`. |

## Change together

- **Config field or section:** `config.hpp` struct, plus parse, validate and serialize in `config.cpp`, a test, `docs/API.md`, the `web/app.js` config card and `web/i18n.js` keys. If the section is safety-relevant, also add it to `kSessionOnlySections`.
- **REST endpoint:** route in `api.cpp`. If it is platform-specific, add an `ApiHooks` member wired in `net.cpp` **and** `simulator/main.cpp`. Also an `engine_rig` test and `docs/API.md`.
- **Error code:** `Err` and `to_string` in `common.hpp`/`common.cpp`, plus `err.<code>` in the server UI i18n (a test enforces it for backend codes).
- **Hardware peripheral:** follow skill `gc-firmware-feature`.
- **Server UI shell or icons:** bump `CACHE` in `server/frontend/public/sw.js`.
- **Third-party asset (font, icon glyph):** add an override annotation in `REUSE.toml`.

## Gotchas

- Tools are not on the system PATH: `cmake` and `ninja` live in `.venv/bin`, linters (`ruff`, `shellcheck`, `clang-tidy`, `actionlint`) in `.venv-ci/bin` and `.tools/bin`. The scripts in `scripts/` set PATH themselves. For a manual call, prefix PATH with these directories.
- `CHECK_EQ` prints both sides with `std::to_string`. For enums and structs use `CHECK(a == b)`, or compare `to_string()` strings.
- clang-tidy `bugprone-branch-clone` rejects identical `switch` branches: merge the cases.
- Simulator `--device-id` must match `gc-sim[0-9a-z]{1,10}`.
- `pkill -f <pattern>` also matches the calling shell. Stop processes by PID or by port.
- Playwright files must go under `.playwright-mcp/` (gitignored); paths outside the project are refused.
- The repository is public. The owner's LAN address and host name live only in the untracked `.env`.
- Two version files (ADR-038): root `VERSION` = firmware (tags `vX.Y.Z`, `release.yml`, `CHANGELOG.md`); `server/VERSION` = server (tags `server-vX.Y.Z`, `release-server.yml`, `server/CHANGELOG.md`). Server changes go to `server/CHANGELOG.md`.
