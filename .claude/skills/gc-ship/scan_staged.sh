#!/usr/bin/env bash
# Scans the staged diff for things that must not reach the public repo: the owner's LAN address and host
# names (read from the untracked .env, so they are never written here), API tokens, private keys.
# Prints offending lines and exits 1; prints "clean" otherwise.
set -uo pipefail
root="$(git rev-parse --show-toplevel)"
pats=('gct_[0-9a-f]{16}' 'github_pat_[A-Za-z0-9_]{20}' 'BEGIN [A-Z ]*PRIVATE KEY')
if [ -f "$root/.env" ]; then
    for key in GC_HTTP_BIND GC_ALLOWED_HOSTS; do
        val=$(grep -E "^$key=" "$root/.env" | cut -d= -f2- || true)
        IFS=',' read -ra parts <<< "$val"
        for v in "${parts[@]}"; do
            v="${v// /}"
            [ -n "$v" ] && [ "$v" != "127.0.0.1" ] && [ "$v" != "localhost" ] && pats+=("$(printf '%s' "$v" | sed 's/[.]/\\./g')")
        done
    done
fi
hits=$(git diff --cached -U0 | grep -E '^\+' | grep -nE "$(IFS='|'; echo "${pats[*]}")" || true)
if [ -n "$hits" ]; then
    echo "$hits" | cut -c1-200
    exit 1
fi
echo "clean"
