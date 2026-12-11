#!/usr/bin/env bash
# GardenControl Server without Docker (development / tests): http://127.0.0.1:18088/
# Uses .venv-server (server/backend/requirements.lock) and the built UI (server/frontend/dist).
# MQTT: set GC_MQTT_HOST (e.g. the isolated test broker from scripts/mqtt-test-broker.sh: 127.0.0.1, port 18883,
# base topic gardencontrol-sim). Data: ./server-data (setup code printed on first start).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
if [ ! -x .venv-server/bin/python ]; then
    python3 -m venv .venv-server
    .venv-server/bin/pip install --only-binary=:all: -r server/backend/requirements.lock
fi
if [ ! -f server/frontend/dist/index.html ]; then
    (cd server/frontend && npm ci --ignore-scripts && npm run build)
fi
export GC_DATA_DIR="${GC_DATA_DIR:-$root/server-data}"
export GC_STATIC_DIR="${GC_STATIC_DIR:-$root/server/frontend/dist}"
export GC_HTTP_HOST="${GC_HTTP_HOST:-127.0.0.1}"
export GC_HTTP_PORT="${GC_HTTP_PORT:-18088}"
export PYTHONPATH="$root/server/backend"
exec .venv-server/bin/python -m gcserver "$@"
