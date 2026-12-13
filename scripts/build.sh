#!/usr/bin/env bash
# Builds both firmware images (controller + commissioning) with the pinned ESP-IDF and packages
# dist/<version>/ (binaries, flash manifest from flasher_args.json, SHA256SUMS, FLASHING.md).
# Never flashes. Usage: scripts/build.sh [--clean]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
# shellcheck disable=SC1091
. scripts/idf-env.sh
if [ "${1:-}" = "--clean" ]; then rm -rf build-esp build-esp-commissioning; fi
idf.py -B build-esp -DSDKCONFIG=build-esp/sdkconfig set-target esp32s3 > /dev/null 2>&1 || true
idf.py -B build-esp -DSDKCONFIG=build-esp/sdkconfig build
idf.py -B build-esp-commissioning -DSDKCONFIG=build-esp-commissioning/sdkconfig \
    -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.commissioning" set-target esp32s3 > /dev/null 2>&1 || true
idf.py -B build-esp-commissioning -DSDKCONFIG=build-esp-commissioning/sdkconfig \
    -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.commissioning" build
grep -q '^CONFIG_GC_COMMISSIONING=y' build-esp-commissioning/sdkconfig || { echo "commissioning flag missing" >&2; exit 1; }
if grep -q '^CONFIG_GC_COMMISSIONING=y' build-esp/sdkconfig; then echo "controller build has commissioning flag" >&2; exit 1; fi
# ADR-036: the bench fault-injection option never reaches dist/ or a release (scripts/build-bench.sh builds it apart).
if grep -q '^CONFIG_GC_BENCH_FAULT_INJECT=y' build-esp/sdkconfig build-esp-commissioning/sdkconfig; then
    echo "release build has CONFIG_GC_BENCH_FAULT_INJECT" >&2
    exit 1
fi
idf.py -B build-esp -DSDKCONFIG=build-esp/sdkconfig size > build-esp/size.txt 2>&1 || true
python3 scripts/package_dist.py
