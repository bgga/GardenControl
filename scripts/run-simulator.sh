#!/usr/bin/env bash
# Builds (if needed) and runs the GardenControl SIMULATOR on http://127.0.0.1:18080/ .
# Extra arguments are passed through (e.g. --outputs 16 --port 18081). State: ./sim-data
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
export PATH="$root/.venv/bin:$PATH"
cmake -S host -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Debug > /dev/null
cmake --build build-host --target gc_simulator > /dev/null
exec build-host/simulator/gc_simulator --data "$root/sim-data" "$@"
