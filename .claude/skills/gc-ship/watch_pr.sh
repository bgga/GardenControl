#!/usr/bin/env bash
# Monitor source for a GardenControl PR: prints a line when the aggregated ci-ok state changes and exits on
# "merge=CLEAN" (ready to merge) or "ci-ok=fail". A feature/** branch carries TWO ci-ok checks (push +
# pull_request runs): all must pass. mergeStateStatus may read BLOCKED/UNSTABLE for a minute after green.
# Usage (Monitor command): .claude/skills/gc-ship/watch_pr.sh <pr-number>
set -uo pipefail
pr="${1:?pr number}"
sleep 30
prev=""
while true; do
    s=$(gh pr checks "$pr" --json name,bucket 2>/dev/null || echo '[]')
    state=$(jq -r '[.[] | select(.name=="ci-ok") | .bucket] as $b
      | if ($b|length)==0 then "none"
        elif any($b[]; .=="fail" or .=="cancel") then "fail"
        elif all($b[]; .=="pass") then "pass" else "pending" end' <<<"$s")
    fails=$(jq -r '[.[] | select(.bucket=="fail" or .bucket=="cancel") | .name] | join(", ")' <<<"$s")
    cur="ci-ok=$state fails=[$fails]"
    [ "$cur" != "$prev" ] && echo "$cur" && prev=$cur
    [ "$state" = fail ] && exit 1
    if [ "$state" = pass ]; then
        m=$(gh pr view "$pr" --json mergeStateStatus --jq .mergeStateStatus 2>/dev/null || echo "?")
        [ "$m" = CLEAN ] && echo "merge=CLEAN" && exit 0
    fi
    sleep 45
done
