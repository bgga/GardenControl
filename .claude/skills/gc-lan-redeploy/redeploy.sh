#!/usr/bin/env bash
# Rebuilds and restarts ONLY the `server` service of the gardencontrol compose project from the working tree,
# keeping the previous image as <image>-prev for rollback; then waits for "healthy" and checks what is served.
# The bind address comes from the untracked .env (GC_HTTP_BIND), never from this file.
# Rollback: docker tag <image>-prev <image> && docker compose --profile sim up -d --no-deps server
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
img=$(docker inspect gardencontrol-server-1 --format '{{.Config.Image}}')
docker tag "$img" "$img-prev"
echo "== build ($img, previous kept as $img-prev)"
docker compose --profile sim build server > /tmp/gc-redeploy-build.log 2>&1 || { tail -20 /tmp/gc-redeploy-build.log; exit 1; }
docker compose --profile sim up -d --no-deps server 2>&1 | tail -2
s=starting
for _ in $(seq 1 45); do s=$(docker inspect gardencontrol-server-1 --format '{{.State.Health.Status}}'); [ "$s" = healthy ] && break; sleep 2; done
echo "health=$s"
bind=$(grep -E '^GC_HTTP_BIND=' .env 2> /dev/null | cut -d= -f2 || true)
b="http://${bind:-127.0.0.1}:8088"
curl -s "$b/api/health"; echo
curl -s "$b/" | grep -o 'assets/index-[A-Za-z0-9_-]*\.\(js\|css\)' | sed 's/^/served: /'
curl -s "$b/sw.js" | grep -o 'gc-shell-v[0-9]*' | sed 's/^/sw cache: /'
[ "$s" = healthy ]
