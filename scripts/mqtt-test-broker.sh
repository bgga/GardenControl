#!/usr/bin/env bash
# Runs the isolated test broker (amqtt, pinned in tools/mqtt-test/requirements.lock) on 127.0.0.1:18883.
# Usage: scripts/mqtt-test-broker.sh            (foreground, Ctrl+C to stop)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
venv="$root/.venv-mqtt"
if [ ! -x "$venv/bin/amqtt" ]; then
    python3 -m venv "$venv"
    "$venv/bin/pip" install -q --require-virtualenv -r "$root/tools/mqtt-test/requirements.lock"
fi
exec "$venv/bin/amqtt" -c "$root/tools/mqtt-test/broker.yaml"
