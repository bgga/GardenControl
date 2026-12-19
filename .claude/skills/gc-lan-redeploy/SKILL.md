---
name: gc-lan-redeploy
description: Rebuilds the owner's local GardenControl server container (compose project gardencontrol) with a rollback tag and health checks. Use when asked to rebuild or redeploy the server container.
---

# Redeploy the local server container

The host runs rootful Docker with the owner's other production containers. Act only on the `gardencontrol` compose project, and only after the owner approves this rebuild in the conversation.

1. Run `.claude/skills/gc-lan-redeploy/redeploy.sh` with `run_in_background` (about 2 minutes). It works from the current working tree, keeps the old image as `<image>-prev`, rebuilds and recreates only `server`, then prints `health=`, `/api/health`, the served asset names and the service-worker cache name.
2. Check the result: `health=healthy`, `mqtt_connected: true`, and the served `assets/index-*.js` equals your local `npm run build` output.
3. Tell the owner to reload the page once. An installed PWA needs to be closed and reopened, and a new home-screen icon needs the shortcut re-added.

**Done when** the script exits 0 and the served assets match the local build.

## Reference

- Rollback: `docker tag <image>-prev <image> && docker compose --profile sim up -d --no-deps server`, where `<image>` comes from `docker inspect gardencontrol-server-1 --format '{{.Config.Image}}'`.
- Database schema bump (`SCHEMA_VERSION` in `server/backend/gcserver/db.py` higher than in the running image): an older server refuses the migrated database, so the rollback above is not enough. Before the redeploy make a consistent copy in the volume: `docker exec gardencontrol-server-1 python -c "import sqlite3;s=sqlite3.connect('/data/gcserver.sqlite');d=sqlite3.connect('/data/gcserver-before-schemaN.sqlite');s.backup(d)"`. Rolling back then means stopping the server and putting that copy back, which loses what was recorded since.
- The `sim-mqtt` and `simulator` containers stay as they are. Rebuild them only when asked: `docker compose --profile sim build simulator && docker compose --profile sim up -d --no-deps simulator`.
- `.env` stays untracked with mode 600. It holds `GC_HTTP_BIND` and `GC_ALLOWED_HOSTS`; keep both out of the repo.
- Login data is the owner's; do not store it in files.
- The simulator panel listens only on `127.0.0.1:18080`.
