---
name: gc-ship
description: Ships GardenControl changes - branch, commit, push, PR, wait for CI, merge, then watch master. Use when asked to push, open or merge a PR, or check CI.
---

# Ship a change

The `master` ruleset accepts changes only through a PR with the required check `ci-ok`. The owner approves each push and each merge separately in the conversation; one approval does not cover the next step. The GitHub token has no Administration scope: repository settings are the owner's job.

1. **Branch** from the latest `origin/master`: `git fetch -q origin master && git switch -c <type>/<topic> origin/master`. If you already work on a branch, check it with `git merge-base --is-ancestor origin/master HEAD`.
2. **Commit** in English. End the message with the attribution lines from the current system reminder. Stage explicit paths, then run `.claude/skills/gc-ship/scan_staged.sh`. Commit only when it prints `clean`. It reads the LAN address and host names from `.env` and also flags tokens and private keys.
3. **Push** (after approval): `git push -u origin <branch>`.
4. **PR:** write the body with the `mattpocock-skills:pr` template (Summary / Evidence / Merge Danger) and end it with the PR attribution from the system reminder. Run `gh pr create --base master --head <branch> --title ... --body-file <file>`.
5. **Wait:** start `Monitor` with command `.claude/skills/gc-ship/watch_pr.sh <pr>` and a timeout of 1800000. It ends on `merge=CLEAN` (ready) or `ci-ok=fail`. On a failure, look at `gh pr checks <pr>` and `gh run view <id> --log-failed | tail -60`.
6. **Merge** (after approval): `gh pr merge <pr> --merge --delete-branch`. Use a merge commit, as for #6–#10. `gh` switches the local checkout to an up-to-date `master`.
7. **Watch master:** start `Monitor` with command `.claude/skills/gc-ship/watch_master.sh` (defaults to the full `origin/master` SHA). When the server image was published, verify its provenance:
   `gh attestation verify oci://ghcr.io/bgga/gardencontrol-server:edge --repo bgga/GardenControl --signer-workflow bgga/GardenControl/.github/workflows/ci.yml --format json | jq -r '.[0].verificationResult.signature.certificate.sourceRepositoryDigest[0:7]'`
   Without `--format json` it prints nothing when not attached to a terminal.

**Done when** the PR is merged, `watch_master.sh` printed `ALL DONE` with every run `success`, and the owner has heard the result.

## CI behaviour worth knowing

- A `feature/**` branch runs CI on both `push` and `pull_request`, so the PR carries **two** `ci-ok` checks. `watch_pr.sh` requires all of them to pass.
- Right after green, `mergeStateStatus` can read `BLOCKED` or `UNSTABLE` for about a minute. Wait for `CLEAN`; do not investigate.
- *Dependency review* can stay `in_progress` with conclusion `success`. Only `ci-ok` and the merge state matter.
- *Publish server image (GHCR)* fails when Sigstore/Rekor has an outage. Later run `gh run rerun <run-id> --failed`. Each rerun pushes a new `edge` image.
- `gh run list --commit` needs the full SHA.
