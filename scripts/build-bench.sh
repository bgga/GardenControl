#!/usr/bin/env bash
# Builds the BENCH TEST controller image (ADR-036): the release controller plus I2C fault injection
# (POST /api/v1/bench/i2c_fault, hw_status BENCH_TEST) for HIL-07, HIL-24 and HIL-25. Never flashes,
# never packages a release. Output: dist/<version>-bench/ (images, SHA256SUMS, FLASHING-BENCH.md).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
# shellcheck disable=SC1091
. scripts/idf-env.sh
b=build-esp-bench
defaults="sdkconfig.defaults;sdkconfig.defaults.bench"
idf.py -B "$b" -DSDKCONFIG="$b/sdkconfig" -DSDKCONFIG_DEFAULTS="$defaults" set-target esp32s3 > /dev/null 2>&1 || true
idf.py -B "$b" -DSDKCONFIG="$b/sdkconfig" -DSDKCONFIG_DEFAULTS="$defaults" build
grep -q '^CONFIG_GC_BENCH_FAULT_INJECT=y' "$b/sdkconfig" || { echo "bench flag missing" >&2; exit 1; }
version="$(tr -d '[:space:]' < VERSION)"
out="dist/${version}-bench"
rm -rf "$out"
mkdir -p "$out"
cp "$b/bootloader/bootloader.bin" "$b/partition_table/partition-table.bin" "$b/ota_data_initial.bin" "$out/"
cp "$b/gardencontrol.bin" "$out/gardencontrol-controller-${version}-bench.bin"
cp "$b/sdkconfig" "$out/sdkconfig"
commit="$(git rev-parse HEAD)"
# Flash addresses from the IDF build (never hard-coded), file names as copied above.
cmd="$(python3 -I - "$b/flasher_args.json" "$version" <<'PY'
import json, os, sys
fa = json.load(open(sys.argv[1]))
names = {"bootloader.bin": "bootloader.bin", "partition-table.bin": "partition-table.bin",
         "ota_data_initial.bin": "ota_data_initial.bin", "gardencontrol.bin": f"gardencontrol-controller-{sys.argv[2]}-bench.bin"}
parts = []
for addr, f in sorted(fa["flash_files"].items(), key=lambda kv: int(kv[0], 16)):
    parts += [addr, names[os.path.basename(f)]]
s = fa["flash_settings"]
print("python -m esptool --chip esp32s3 -p PORT -b 460800 --before default_reset --after hard_reset write_flash "
      f"--flash_mode {s['flash_mode']} --flash_size {s['flash_size']} --flash_freq {s['flash_freq']} " + " ".join(parts))
PY
)"
dirty="$(git status --porcelain | grep -q . && echo yes || echo no)"
cat > "$out/FLASHING-BENCH.md" <<MD
# GardenControl ${version} — BENCH TEST image (ADR-036)

**Not a release.** Controller image with relay-expander I2C fault injection for HIL-07, HIL-24 and HIL-25. The panel
and \`GET info\` report \`hw_status: BENCH_TEST\`. Valves must stay disconnected. After the tests, flash the release
controller image again.

Git commit: ${commit} (uncommitted changes: ${dirty}).

    ${cmd}

NVS (password, configuration, tokens) is kept. Fault: panel System → "Test awarii I2C", or
\`POST /api/v1/bench/i2c_fault {"duration_ms": 100-60000}\` with a password session.
MD
(cd "$out" && sha256sum ./*.bin FLASHING-BENCH.md sdkconfig | sed 's#  \./#  #' > SHA256SUMS)
echo "bench image: $out"
