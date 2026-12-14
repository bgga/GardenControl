#!/usr/bin/env bash
# Static analysis (same commands locally and in CI). Prerequisites: scripts/setup-dev.sh --only host,lint,tools
# Usage: scripts/lint.sh [--only python,shell,cpp,workflows,compose,docs]
#   python     ruff (ruff.toml: bugs + security rules)
#   shell      shellcheck scripts/*.sh, scripts/ci/*.sh, .claude/skills/*/*.sh
#   cpp        clang-tidy on the portable core + simulator (.clang-tidy, compile_commands from a host build)
#   workflows  actionlint + zizmor on .github/workflows, action pins (scripts/ci/verify_action_pins.py)
#   compose    docker compose config (skipped when docker is not installed)
#   docs       relative links and heading anchors in Markdown (scripts/ci/check_md_links.py)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
export PATH="$root/.venv-ci/bin:$root/.tools/bin:$root/.venv/bin:$PATH"
only="python,shell,cpp,workflows,compose,docs"
if [ "${1:-}" = "--only" ]; then only="${2:?--only needs a list}"; fi
want() { [[ ",$only," == *",$1,"* ]]; }
run() { echo "== $*"; "$@"; }

if want python; then
    run ruff check --no-cache --output-format concise .
fi
if want shell; then
    run shellcheck scripts/*.sh scripts/ci/*.sh .claude/skills/*/*.sh
fi
if want cpp; then
    run cmake -S host -B build-host-tidy -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > /dev/null
    # Generated sources (embedded web assets) must exist before analysis.
    run cmake --build build-host-tidy > /dev/null
    files=$(python3 -c "import json; print('\n'.join(e['file'] for e in json.load(open('build-host-tidy/compile_commands.json')) if '/components/' in e['file'] or '/simulator/' in e['file']))")
    echo "== clang-tidy ($(echo "$files" | wc -l) files, .clang-tidy)"
    echo "$files" | xargs -P "$(nproc)" -n 1 clang-tidy -p build-host-tidy --quiet
fi
if want workflows; then
    if [ -d .github/workflows ]; then
        run actionlint
        # Online audits (impostor commits, known-vulnerable actions) run only when GH_TOKEN is set (CI).
        if [ -n "${GH_TOKEN:-}" ]; then run zizmor --persona regular .github; else run zizmor --offline --persona regular .github; fi
        run python3 scripts/ci/verify_action_pins.py
    fi
fi
if want compose; then
    if command -v docker > /dev/null && docker compose version > /dev/null 2>&1; then
        for f in "" "--profile mqtt" "--profile sim"; do
            # shellcheck disable=SC2086
            run docker compose $f config -q
        done
        GC_PUBLIC_HOST=garden.example.lan GC_TRAEFIK_NETWORK=traefik run docker compose -f compose.yaml -f compose.traefik.yaml config -q
        # The server release package rewrites compose.yaml (published image, no simulator): validate it too.
        pkg="$(mktemp -d)"
        mkdir -p "$pkg/server/deploy" && cp server/deploy/mosquitto.conf server/deploy/mosquitto.acl \
            server/deploy/mqtt_password.example "$pkg/server/deploy/"
        python3 -c 'import sys; sys.path.insert(0, "scripts"); import package_server_release as p; sys.stdout.write(p.release_compose(open("compose.yaml").read(), "ghcr.io/example/gardencontrol-server:0.0.0"))' > "$pkg/compose.yaml"
        (cd "$pkg" && run docker compose config -q && run docker compose --profile mqtt config -q)
        rm -rf "$pkg"
    else
        echo "== docker compose not available: compose validation skipped"
    fi
fi
if want docs; then
    run python3 scripts/ci/check_md_links.py
fi
echo "LINT PASSED ($only)"
