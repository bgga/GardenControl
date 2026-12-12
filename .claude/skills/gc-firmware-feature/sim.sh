#!/usr/bin/env bash
# Throwaway host simulator for REST smoke tests (127.0.0.1 only; build-host must be built).
#   sim.sh up <port> <empty-dir>   start, finish auth/setup, write <dir>/env (BASE, TOKEN) and print it
#   sim.sh down <dir>              stop by PID (pkill -f would also match the calling shell)
# Then: . <dir>/env; curl -s -H "Authorization: Bearer $TOKEN" "$BASE/status"
set -euo pipefail
root="$(git rev-parse --show-toplevel)"
case "${1:-}" in
up)
    port="${2:?port}"; dir="${3:?dir}"; mkdir -p "$dir"
    # Device id must match gc-sim[0-9a-z]{1,10}.
    "$root/build-host/simulator/gc_simulator" --port "$port" --data "$dir/data" --device-id "gc-sim$port" > "$dir/sim.log" 2>&1 &
    echo $! > "$dir/sim.pid"
    for _ in $(seq 1 60); do grep -q "SETUP CODE" "$dir/sim.log" && break; sleep 0.25; done
    code=$(grep -o "SETUP CODE: [^ ]*" "$dir/sim.log" | awk '{print $3}')
    base="http://127.0.0.1:$port/api/v1"
    token=$(curl -s -X POST -H 'Content-Type: application/json' -d "{\"code\":\"$code\",\"password\":\"sim-test-password\"}" \
        "$base/auth/setup" | python3 -c 'import sys,json;print(json.load(sys.stdin)["token"])')
    printf 'BASE=%s\nTOKEN=%s\n' "$base" "$token" > "$dir/env"
    cat "$dir/env"
    ;;
down)
    dir="${2:?dir}"
    if [ -f "$dir/sim.pid" ]; then kill "$(cat "$dir/sim.pid")" 2> /dev/null || true; rm -f "$dir/sim.pid"; fi
    echo "stopped"
    ;;
*) sed -n '2,6p' "$0"; exit 2 ;;
esac
