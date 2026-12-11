#!/usr/bin/env bash
# Host regression: unit tests (plain, ASan+UBSan, TSan), JS syntax check, simulator fault simulations,
# MQTT end-to-end test, GardenControl Server tests (pytest + end-to-end/failure test with two simulators).
# Usage: scripts/test.sh [--quick]   (--quick: plain build only)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
export PATH="$root/.venv/bin:$PATH"
quick=0; [ "${1:-}" = "--quick" ] && quick=1
run() { echo "== $*"; "$@"; }

run cmake -S host -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Debug > /dev/null
run cmake --build build-host
run build-host/tests/gc_tests
if [ $quick -eq 0 ]; then
    run cmake -S host -B build-host-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGC_SANITIZE=ON > /dev/null
    run cmake --build build-host-asan
    UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 run build-host-asan/tests/gc_tests
    run cmake -S host -B build-host-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGC_TSAN=ON > /dev/null
    run cmake --build build-host-tsan
    TSAN_OPTIONS=halt_on_error=1 run build-host-tsan/tests/gc_tests
fi
if command -v node > /dev/null; then
    for f in web/app.js web/i18n.js; do run node --check "$f"; done
else
    echo "== node not found: JS syntax check skipped"
fi
fsdir="$(mktemp -d)"
run python3 -I tests/integration/test_fault_sim.py build-host/simulator/gc_simulator "$fsdir" 18124
rm -rf "$fsdir"
if [ -x .venv-mqtt/bin/python ]; then
    run .venv-mqtt/bin/python -I tests/integration/test_mqtt_sim.py --sim build-host/simulator/gc_simulator
else
    echo "== .venv-mqtt missing: MQTT end-to-end test skipped (run scripts/mqtt-test-broker.sh once to create it)"
fi
if [ -x .venv-server/bin/python ]; then
    (cd server/backend && run ../../.venv-server/bin/python -m pytest -q -p no:cacheprovider -W ignore::DeprecationWarning)
    if [ -x .venv-mqtt/bin/amqtt ]; then
        run .venv-server/bin/python -I tests/integration/test_server_sim.py --sim build-host/simulator/gc_simulator
    fi
else
    echo "== .venv-server missing: server tests skipped (see docs/SERVER.md)"
fi
echo "ALL HOST TESTS PASSED"
