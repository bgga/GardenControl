#!/usr/bin/env python3
"""Checks that every external GitHub Action is pinned to a full commit SHA with a version comment
(`uses: owner/repo@<40 hex> # vX.Y.Z`).

With GH_TOKEN set (CI, or `GH_TOKEN=$(gh auth token)` locally) it also verifies online, via the GitHub API,
that the version tag resolves to exactly that commit, that the commit's signature is verified by GitHub and
that the commit is part of the action repository's default branch (not a fork or orphan commit).
Stdlib only. Exit code 1 on any violation."""
import json
import os
import pathlib
import re
import sys
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[2]
USES = re.compile(r"^\s*(?:-\s*)?uses:\s*([^\s#]+)\s*(?:#\s*(\S+))?")
SHA = re.compile(r"^[0-9a-f]{40}$")


def api(path: str, token: str):
    req = urllib.request.Request(f"https://api.github.com/{path}", headers={
        "Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "gardencontrol-ci-pin-check"})
    with urllib.request.urlopen(req, timeout=20) as r:  # noqa: S310 - fixed https host
        return json.load(r)


def main() -> int:
    files = sorted((ROOT / ".github").rglob("*.y*ml"))
    pins: dict[tuple[str, str], str] = {}
    errors = []
    for f in files:
        for n, line in enumerate(f.read_text().splitlines(), 1):
            m = USES.match(line)
            if not m:
                continue
            ref, comment = m.group(1), m.group(2)
            where = f"{f.relative_to(ROOT)}:{n}"
            if ref.startswith("./"):
                continue
            if ref.startswith("docker://"):
                if "@sha256:" not in ref:
                    errors.append(f"{where}: docker action without digest: {ref}")
                continue
            if "@" not in ref:
                errors.append(f"{where}: missing ref: {ref}")
                continue
            action, sha = ref.rsplit("@", 1)
            if not SHA.match(sha):
                errors.append(f"{where}: not pinned to a commit SHA: {ref}")
                continue
            if not comment or not re.match(r"^v\d", comment):
                errors.append(f"{where}: missing version comment (# vX.Y.Z) for {ref}")
                continue
            repo = "/".join(action.split("/")[:2])
            prev = pins.setdefault((repo, sha), comment)
            if prev != comment:
                errors.append(f"{where}: {repo}@{sha} labelled both {prev} and {comment}")
    token = os.environ.get("GH_TOKEN", "")
    if token:
        for (repo, sha), tag in sorted(pins.items()):
            try:
                tag_sha = api(f"repos/{repo}/commits/{tag}", token)["sha"]
                commit = api(f"repos/{repo}/commits/{sha}", token)
                default = api(f"repos/{repo}", token)["default_branch"]
                status = api(f"repos/{repo}/compare/{default}...{sha}", token)["status"]
            except urllib.error.HTTPError as e:
                errors.append(f"{repo}@{sha} ({tag}): GitHub API error {e.code}")
                continue
            ver = commit["commit"]["verification"]
            ok = tag_sha == sha and ver["verified"] and status in ("behind", "identical")
            print(f"{'ok  ' if ok else 'FAIL'} {repo}@{sha[:12]} {tag}: tag->{tag_sha[:12]} "
                  f"signature={ver['reason']} on_{default}={status}")
            if tag_sha != sha:
                errors.append(f"{repo}: tag {tag} points to {tag_sha}, pinned {sha}")
            if not ver["verified"]:
                errors.append(f"{repo}@{sha}: commit signature not verified ({ver['reason']})")
            if status not in ("behind", "identical"):
                errors.append(f"{repo}@{sha}: not on {default} (compare status {status})")
    else:
        print("GH_TOKEN not set: format check only (tags, signatures and branch membership not verified)")
    print(f"{len(pins)} pinned action(s) in {len(files)} file(s)")
    for e in errors:
        print("ERROR", e)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
