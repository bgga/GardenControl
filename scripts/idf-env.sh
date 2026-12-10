#!/usr/bin/env bash
# Source this file: activates the project-local, pinned ESP-IDF toolchain (no global changes).
_gc_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export IDF_PATH="$_gc_root/.toolchain/esp-idf"
export IDF_TOOLS_PATH="$_gc_root/.toolchain/espressif"
# shellcheck disable=SC1091
. "$IDF_PATH/export.sh" > /dev/null
