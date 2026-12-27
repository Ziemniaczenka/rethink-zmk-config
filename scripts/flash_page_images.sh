#!/usr/bin/env bash
# Copyright (c) 2026 Ziemniaczenka
# SPDX-License-Identifier: MIT
#
# Puts the latest release's images where the flashing page looks for them:
#   flash_page_images.sh docs/flash/firmware
# Drafts and pre-releases don't count. Without a release the list is empty.
# Needs gh and jq; GITHUB_REPOSITORY as in GitHub Actions.
set -euo pipefail

out="$1"
repo="${GITHUB_REPOSITORY:-Ziemniaczenka/rethink-zmk-config}"

version="$(gh release list --repo "$repo" --json tagName,isLatest --jq '.[] | select(.isLatest) | .tagName')"
mkdir -p "$out"
if [ -z "$version" ]; then
  echo '{"version": null, "files": []}' > "$out/index.json"
  echo "No release yet"
  exit
fi

# A folder for each version: browsers may keep an old image for a while
mkdir -p "$out/$version"
gh release download "$version" --repo "$repo" --dir "$out/$version" --clobber \
  --pattern '*.signed.bin' --pattern SHA256SUMS.txt
cd "$out/$version"
sha256sum --check SHA256SUMS.txt
printf '%s\n' *.signed.bin | jq -R . | jq -s --arg version "$version" '{version: $version, files: .}' > ../index.json
cat ../index.json
