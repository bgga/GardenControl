#!/usr/bin/env bash
# Downloads the firmware zips of the published (non-draft) GitHub Releases for the installer site, verifies
# each against its release SHA256SUMS and its build provenance attestation, and unpacks it.
# Prints one `--release <dir>:<prerelease|stable>:<tag>` argument pair per line (for build_installer.py).
# Usage: GH_REPO=owner/name scripts/ci/collect_releases.sh <work dir> [max releases]   (needs gh, GH_TOKEN)
set -euo pipefail
work="${1:?work dir}"
max="${2:-10}"
repo="${GH_REPO:?GH_REPO required}"
mkdir -p "$work"
gh release list --exclude-drafts --limit "$max" --json tagName,isPrerelease \
    --jq '.[] | "\(.tagName) \(.isPrerelease)"' | while read -r tag pre; do
    if ! [[ "$tag" =~ ^v([0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?)$ ]]; then
        echo "skip $tag: not a version tag" >&2; continue
    fi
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
