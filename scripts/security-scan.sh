#!/usr/bin/env bash
# Security scans (same commands locally and in CI). Prerequisite: scripts/setup-dev.sh --only tools
# Usage:
#   scripts/security-scan.sh secrets [<git range>]   gitleaks over the git history (default: all commits)
#   scripts/security-scan.sh deps                    osv-scanner over all dependency lock files
#   scripts/security-scan.sh image <image ref>       osv-scanner over a local container image (OS + language packages);
#                                                    blocks High/Critical findings that have a fix in the image's distro
# Exit code 1 on findings. Findings are printed redacted (no secret values in logs).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
export PATH="$root/.tools/bin:$PATH"
run() { echo "== $*"; "$@"; }

case "${1:-}" in
    secrets)
        if [ -n "${2:-}" ]; then
            run gitleaks git --no-banner --redact --exit-code 1 --log-opts="$2" .
        else
            run gitleaks git --no-banner --redact --exit-code 1 --log-opts="--all" .
        fi
        ;;
    deps)
        args=()
        for f in server/backend/requirements.lock server/backend/requirements-dev.lock tools/host/requirements.lock \
                 tools/mqtt-test/requirements.lock tools/ci/requirements.lock; do
            [ -f "$f" ] && args+=(-L "requirements.txt:$f")
        done
        [ -f server/frontend/package-lock.json ] && args+=(-L server/frontend/package-lock.json)
        run osv-scanner scan source "${args[@]}"
        ;;
    image)
        # Full report for the log; the gate blocks only fixable High/Critical findings (scripts/ci/osv_image_gate.py).
        report="$(mktemp)"
        osv-scanner scan image "${2:?image reference required}" || true
        osv-scanner scan image --format json "$2" > "$report" || true
        run python3 scripts/ci/osv_image_gate.py "$report"
        rm -f "$report"
        ;;
    *)
        echo "usage: $0 secrets [<git range>] | deps | image <ref>" >&2
        exit 2
        ;;
esac
