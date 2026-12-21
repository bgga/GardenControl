#!/usr/bin/env bash
# Host regression: unit tests (plain, ASan+UBSan, TSan), JS syntax check, simulator fault simulations,
# MQTT and sensor end-to-end tests, GardenControl Server tests (pytest + end-to-end/failure test with two simulators),
# server UI tests (typecheck + vitest).
# Usage: scripts/test.sh [--quick] [--only stage,stage,...]
#   --quick  everything except the ASan/TSan builds
#   --only   stages: unit asan tsan js fault mqtt server server-e2e frontend (default: all)
# GC_TEST_STRICT=1 (set in CI): a stage whose prerequisites are missing fails instead of being skipped.
# Prerequisites: scripts/setup-dev.sh (venvs, node_modules).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
export PATH="$root/.venv/bin:$PATH"
stages="unit,asan,tsan,js,fault,mqtt,server,server-e2e,frontend"
while [ $# -gt 0 ]; do
    case "$1" in
        --quick) stages="unit,js,fault,mqtt,server,server-e2e,frontend" ;;
        --only) stages="${2:?--only needs a list}"; shift ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done
want() { [[ ",$stages," == *",$1,"* ]]; }
run() { echo "== $*"; "$@"; }
skip() {
    if [ "${GC_TEST_STRICT:-0}" = "1" ]; then echo "== ERROR: $1 (GC_TEST_STRICT=1)" >&2; exit 1; fi
    echo "== $1: skipped"
}
debug_built=0
debug_build() {
    [ $debug_built -eq 1 ] && return
    run cmake -S host -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Debug > /dev/null
    run cmake --build build-host
    debug_built=1
}

if want unit; then
    debug_build
    run build-host/tests/gc_tests
fi
if want asan; then
    run cmake -S host -B build-host-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGC_SANITIZE=ON > /dev/null
    run cmake --build build-host-asan
    UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 run build-host-asan/tests/gc_tests
fi
if want tsan; then
    run cmake -S host -B build-host-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGC_TSAN=ON > /dev/null
    run cmake --build build-host-tsan
    TSAN_OPTIONS=halt_on_error=1 run build-host-tsan/tests/gc_tests
fi
if want js; then
    if command -v node > /dev/null; then
        for f in web/app.js web/i18n.js; do run node --check "$f"; done
        run node tests/js/check_panel_texts.mjs
    else
        skip "node not found: JS syntax check"
    fi
fi
if want fault; then
    debug_build
    fsdir="$(mktemp -d)"
    run python3 -I tests/integration/test_fault_sim.py build-host/simulator/gc_simulator "$fsdir" 18124
    rm -rf "$fsdir"
fi
if want mqtt; then
    if [ -x .venv-mqtt/bin/python ]; then
        debug_build
        run .venv-mqtt/bin/python -I tests/integration/test_mqtt_sim.py --sim build-host/simulator/gc_simulator
        run .venv-mqtt/bin/python -I tests/integration/test_sensors_sim.py --sim build-host/simulator/gc_simulator
    else
        skip ".venv-mqtt missing (scripts/setup-dev.sh): MQTT end-to-end test"
    fi
fi
if want server; then
    if [ -x .venv-server/bin/python ]; then
        (cd server/backend && run ../../.venv-server/bin/python -m pytest -q -p no:cacheprovider -W ignore::DeprecationWarning)
    else
        skip ".venv-server missing (scripts/setup-dev.sh): server tests"
    fi
fi
if want server-e2e; then
    if [ -x .venv-server/bin/python ] && [ -x .venv-mqtt/bin/amqtt ]; then
        debug_build
        run .venv-server/bin/python -I tests/integration/test_server_sim.py --sim build-host/simulator/gc_simulator
    else
        skip ".venv-server or .venv-mqtt missing (scripts/setup-dev.sh): server end-to-end test"
    fi
fi
if want frontend; then
    if [ -d server/frontend/node_modules ]; then
        (cd server/frontend && run npm run --silent typecheck && run npm test --silent)
    else
        skip "server/frontend/node_modules missing (scripts/setup-dev.sh): UI tests"
    fi
fi
echo "ALL HOST TESTS PASSED ($stages)"
