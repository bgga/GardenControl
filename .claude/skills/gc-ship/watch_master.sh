#!/usr/bin/env bash
# Monitor source after a merge: prints each finished workflow run on master for the merge commit, then
# "ALL DONE". gh run list --commit needs the FULL sha (a short sha matches nothing).
# Usage (Monitor command): .claude/skills/gc-ship/watch_master.sh [<full-sha>]   (default: origin/master)
set -uo pipefail
git fetch -q origin master 2>/dev/null || true
sha="${1:-$(git rev-parse origin/master)}"
sleep 30
prev=""
while true; do
    r=$(gh run list --branch master --commit "$sha" --json workflowName,status,conclusion,databaseId 2>/dev/null || echo '[]')
    cur=$(jq -r '.[] | select(.status=="completed") | "\(.workflowName): \(.conclusion) (run \(.databaseId))"' <<<"$r" | sort)
    [ "$cur" != "$prev" ] && { comm -13 <(echo "$prev") <(echo "$cur"); prev=$cur; }
    if jq -e 'length>0 and all(.status=="completed")' <<<"$r" > /dev/null; then
        echo "ALL DONE ($(jq length <<<"$r") runs)"
        exit 0
    fi
    sleep 45
done
