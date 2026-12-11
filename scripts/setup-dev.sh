#!/usr/bin/env bash
# Prepares the project-local development/CI environment from pinned lock files (no sudo, nothing global):
#   host      .venv       cmake + ninja                    (tools/host/requirements.lock, hashes)
#   mqtt      .venv-mqtt  amqtt test broker                (tools/mqtt-test/requirements.lock)
#   server    .venv-server GardenControl Server + pytest   (server/backend/requirements{,-dev}.lock)
#   frontend  server/frontend/node_modules                 (npm ci, install scripts disabled)
#   lint      .venv-ci    ruff, zizmor, shellcheck, clang-tidy (tools/ci/requirements.lock, hashes)
#   tools     .tools/bin  actionlint, gitleaks, osv-scanner (tools/ci/tools.sha256, verified downloads)
# Usage: scripts/setup-dev.sh [--only host,mqtt,...]   (default: everything that exists in this tree)
# The ESP-IDF toolchain is separate: scripts/setup-toolchain.sh.
# GC_ROOT=<dir>: prepare another source tree (release builds of older tags); lock files missing there are
# taken from this script's tree.
set -euo pipefail
self="$(cd "$(dirname "$0")/.." && pwd)"
root="${GC_ROOT:-$self}"
cd "$root"
lock() { if [ -f "$root/$1" ]; then echo "$root/$1"; else echo "$self/$1"; fi; }
only="host,mqtt,server,frontend,lint,tools"
if [ "${1:-}" = "--only" ]; then only="${2:?--only needs a list}"; fi
want() { [[ ",$only," == *",$1,"* ]]; }
py="${PYTHON:-python3}"

venv() {  # venv <dir> <pip args...>
    local dir="$1"; shift
    [ -x "$dir/bin/python" ] || "$py" -m venv "$dir"
    "$dir/bin/pip" install -q --disable-pip-version-check --require-virtualenv "$@"
}

if want host; then
    echo "== host tools (.venv)"
    venv .venv --require-hashes --only-binary=:all: -r "$(lock tools/host/requirements.lock)"
fi
if want mqtt; then
    echo "== MQTT test broker (.venv-mqtt)"
    venv .venv-mqtt -r "$(lock tools/mqtt-test/requirements.lock)"
fi
if want server && [ -f server/backend/requirements.lock ]; then
    echo "== server (.venv-server)"
    venv .venv-server --only-binary=:all: -r server/backend/requirements.lock -r server/backend/requirements-dev.lock
fi
if want frontend && [ -f server/frontend/package-lock.json ]; then
    echo "== frontend (npm ci)"
    (cd server/frontend && npm ci --ignore-scripts --no-audit --no-fund)
fi
if want lint; then
    echo "== lint tools (.venv-ci)"
    venv .venv-ci --require-hashes --only-binary=:all: -r "$(lock tools/ci/requirements.lock)"
fi
if want tools; then
    echo "== tool binaries (.tools/bin)"
    mkdir -p .tools/bin .tools/dl
    while read -r name version url sum; do
        [ -z "$name" ] || [ "${name:0:1}" = "#" ] && continue
        stamp=".tools/bin/.$name-$version"
        [ -f "$stamp" ] && continue
        file=".tools/dl/$(basename "$url")"
        curl -fsSL --proto '=https' --tlsv1.2 -o "$file" "$url"
        echo "$sum  $file" | sha256sum -c --quiet -
        case "$file" in
            *.tar.gz) tar -xzf "$file" -C .tools/bin "$name" ;;
            *) install -m 0755 "$file" ".tools/bin/$name" ;;
        esac
        rm -f .tools/bin/."$name"-* && touch "$stamp"
        echo "   $name $version OK (sha256 verified)"
    done < "$(lock tools/ci/tools.sha256)"
fi
echo "setup-dev: done ($only)"
