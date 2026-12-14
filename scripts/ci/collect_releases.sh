#!/usr/bin/env bash
# Downloads the firmware zips of the published (non-draft) GitHub Releases for the installer site, verifies
# each against its release SHA256SUMS and its build provenance attestation, and unpacks it.
# Prints one `--release <dir>:<prerelease|stable>:<tag>` argument pair per line (for build_installer.py).
# Only firmware releases (tags vX.Y.Z) count towards [max releases]; server releases (server-vX.Y.Z, ADR-038) are
# skipped without taking a slot.
# Usage: GH_REPO=owner/name scripts/ci/collect_releases.sh <work dir> [max releases]   (needs gh, GH_TOKEN)
set -euo pipefail
work="${1:?work dir}"
max="${2:-10}"
[[ "$max" =~ ^[1-9][0-9]{0,2}$ ]] || { echo "max releases must be 1-999" >&2; exit 2; }
repo="${GH_REPO:?GH_REPO required}"
mkdir -p "$work"
found=0
gh release list --exclude-drafts --limit 200 --json tagName,isPrerelease \
    --jq '.[] | "\(.tagName) \(.isPrerelease)"' | while read -r tag pre; do
    if ! [[ "$tag" =~ ^v([0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?)$ ]]; then
        echo "skip $tag: not a firmware version tag" >&2; continue
    fi
    # `continue`, not `break`: an early exit of the loop could kill gh with SIGPIPE (pipefail).
    if [ "$found" -ge "$max" ]; then continue; fi
    found=$((found + 1))
    version="${BASH_REMATCH[1]}"
    dir="$work/$tag"
    mkdir -p "$dir"
    if ! gh release download "$tag" --dir "$dir" --clobber -p "gardencontrol-firmware-$version.zip" -p SHA256SUMS 2> /dev/null; then
        echo "skip $tag: no firmware zip in the release" >&2; continue
    fi
    (cd "$dir" && grep " gardencontrol-firmware-$version.zip\$" SHA256SUMS | sha256sum -c --quiet -) >&2
    # Built by the release workflow of this repository, not just by any workflow in it (audit A-4).
    gh attestation verify "$dir/gardencontrol-firmware-$version.zip" --repo "$repo" \
        --signer-workflow "$repo/.github/workflows/release.yml" > /dev/null
    echo "verified $tag (sha256 + attestation)" >&2
    unzip -q -o "$dir/gardencontrol-firmware-$version.zip" -d "$dir/x"
    status=$([ "$pre" = "true" ] && echo prerelease || echo stable)
    echo "--release"
    echo "$dir/x/gardencontrol-firmware-$version:$status:$tag"
done
