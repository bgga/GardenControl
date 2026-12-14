#!/usr/bin/env bash
# Smoke test of a locally built server image with the same hardening as compose.yaml (read-only root,
# no capabilities, no-new-privileges, non-root user): health endpoint, version, user, setup code.
# Usage: scripts/ci/docker_smoke.sh <image> [host port]   (binds 127.0.0.1 only; removes its container)
set -euo pipefail
image="${1:?image required}"
port="${2:-18089}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
name="gc-smoke-$$"
cleanup() { docker rm -f "$name" > /dev/null 2>&1 || true; }
trap cleanup EXIT
docker run -d --name "$name" --read-only --tmpfs /tmp --cap-drop ALL --security-opt no-new-privileges:true \
    -p "127.0.0.1:$port:8088" "$image" > /dev/null
ok=0
for _ in $(seq 1 60); do
    if body="$(curl -fsS "http://127.0.0.1:$port/api/health" 2>/dev/null)"; then ok=1; break; fi
    sleep 1
done
if [ $ok -ne 1 ]; then docker logs "$name"; echo "FAIL: /api/health not reachable" >&2; exit 1; fi
echo "health: $body"
# The server has its own version (server/VERSION, ADR-038).
expected="$(cat "$root/server/VERSION")"
python3 - "$body" "$expected" <<'EOF'
import json, sys
h = json.loads(sys.argv[1])
assert h["status"] == "ok", h
assert h["version"] == sys.argv[2], f"image reports {h['version']}, server/VERSION is {sys.argv[2]}"
EOF
uid="$(docker exec "$name" id -u)"
[ "$uid" != "0" ] || { echo "FAIL: container runs as root" >&2; exit 1; }
# Capture first: `docker logs | grep -q` fails under pipefail when grep exits early (SIGPIPE).
logs="$(docker logs "$name" 2>&1)"
grep -q "SETUP CODE" <<< "$logs" || { echo "FAIL: no setup code on first start" >&2; exit 1; }
curl -fsS -o /dev/null "http://127.0.0.1:$port/" || { echo "FAIL: UI not served" >&2; exit 1; }
for _ in $(seq 1 75); do
    state="$(docker inspect -f '{{.State.Health.Status}}' "$name")"
    [ "$state" = "healthy" ] && break
    sleep 1
done
[ "$state" = "healthy" ] || { echo "FAIL: container health is $state" >&2; exit 1; }
echo "SMOKE PASS: $image (uid $uid, healthy, version $expected)"
