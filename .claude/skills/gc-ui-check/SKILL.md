---
name: gc-ui-check
description: Visual checks of GardenControl UIs and README screenshots - Vite dev proxy, isolated two-simulator demo, Playwright audits (console, CSP, mobile overflow). Use when changing or screenshotting the server UI or controller panel.
---

# UI checks and screenshots

Pick the branch that fits:

- **Live look at the server UI against a running server:** start `GC_DEV_API=http://<host>:8088 npx vite --strictPort` in `server/frontend` with `run_in_background`, then open `http://127.0.0.1:5173`. The host comes from `.env` (`GC_HTTP_BIND`); the owner gives the login. Stop it with `TaskStop` when done.
- **Screenshots or demo data, without touching the owner's server:**
  1. `cd server/frontend && npm run build`. The scratch server serves `dist/`.
  2. In the background: `python3 .claude/skills/gc-ui-check/demo_env.py <empty-scratch-dir>`. Wait for `DEMO READY http://127.0.0.1:18088 admin/demo-admin-password`.
  3. For statistics, run `python3 .claude/skills/gc-ui-check/seed_demo_runs.py <dir>/server/gcserver.sqlite`. The README labels them demo data.
  4. README shots: `browser_run_code_unsafe` with `filename: ".claude/skills/gc-ui-check/readme_shots.js"`. It writes `.playwright-mcp/readme/*.png` and returns the console errors.
  5. Copy the shots to `docs/images/`. Look at each one before using it.
  6. Stop the demo with `TaskStop`, then confirm `ss -ltn | grep -E ':(18088|18201|18202|18883) '` prints nothing.
- **Controller panel (`web/`):** `.claude/skills/gc-firmware-feature/sim.sh up <port> <dir>`. Open `http://127.0.0.1:<port>/` and log in with password `sim-test-password`.

## Audits

After logging in on the target origin, run `browser_run_code_unsafe` with `filename: ".claude/skills/gc-ui-check/ui_audit.js"`. It checks every server UI page at 390 px.

**Pass when** `overflow` is `{}`, `errors` is `[]` and `fontErrors` is `0`.

For a production build also run `python3 scripts/ci/check_ui_csp.py server/frontend/dist`. It must print `OK`.

## Notes

- Screenshots, scripts and logs for Playwright go under `.playwright-mcp/` (gitignored).
- For a full-page desktop screenshot, set the viewport height to `scrollHeight` (as `readme_shots.js` does); otherwise the sticky sidebar stops at the viewport height.
- The weather integration stays disabled in the demo, so no external requests are made.
- Design rules and tokens: `server/frontend/DESIGN.md`. Chart colours are validated with the `dataviz` skill script.
