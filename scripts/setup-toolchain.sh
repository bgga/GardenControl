#!/usr/bin/env bash
# Installs the pinned ESP-IDF toolchain into .toolchain/ (project-local; no sudo, no global changes).
# Pinned: ESP-IDF v5.5.6 (commit 880a203ae603d08a94d06aa01e0d6761958e5e9e), target esp32s3.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
IDF_TAG="v5.5.6"
IDF_COMMIT="880a203ae603d08a94d06aa01e0d6761958e5e9e"
export IDF_PATH="$root/.toolchain/esp-idf"
export IDF_TOOLS_PATH="$root/.toolchain/espressif"
mkdir -p "$root/.toolchain"
if [ ! -d "$IDF_PATH/.git" ]; then
    git clone --depth 1 --branch "$IDF_TAG" --recurse-submodules --shallow-submodules \
        https://github.com/espressif/esp-idf.git "$IDF_PATH"
fi
actual="$(git -C "$IDF_PATH" rev-parse HEAD)"
if [ "$actual" != "$IDF_COMMIT" ]; then
    echo "ERROR: ESP-IDF commit $actual does not match pinned $IDF_COMMIT" >&2
    exit 1
fi
"$IDF_PATH/install.sh" esp32s3
echo "Toolchain ready. Activate with: . scripts/idf-env.sh"
