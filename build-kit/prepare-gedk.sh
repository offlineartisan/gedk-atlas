#!/usr/bin/env bash
# Populate a fresh directory with the GEDK sources needed for Atlas.
set -euo pipefail
revision=e705a6e67b7d870d54cbaefdec0e7237d589b994
output=${1:?Usage: prepare-gedk.sh NEW_DIRECTORY}
kit=$(cd "$(dirname "$0")" && pwd)
paths=(Cargo.toml Cargo.lock README.md LICENSE THIRD_PARTY_NOTICES.md crates/gedk crates/gedk-platform crates/gedk-renderer crates/gedk-fx-audio)
mkdir -p "$(dirname "$output")"
mkdir "$output"
if [[ -n "${GEDK_GIT:-}" ]]; then
  git -C "$GEDK_GIT" archive "$revision" -- "${paths[@]}" | tar -xf - -C "$output"
else
  # Avoid downloading the rest of the Workbench repository.
  tmp=$(mktemp -d "$output/.source-XXXXXXXX")
  trap 'rm -rf "$tmp"' EXIT
  git init -q "$tmp"
  git -C "$tmp" remote add origin https://github.com/offlineartisan/gedk.git
  git -C "$tmp" fetch -q --depth=1 --filter=blob:none --no-tags origin "$revision"
  git -C "$tmp" sparse-checkout set --cone crates/gedk crates/gedk-platform crates/gedk-renderer crates/gedk-fx-audio
  git -C "$tmp" checkout -q --detach "$revision"
  cp -R "$tmp"/Cargo.toml "$tmp"/Cargo.lock "$tmp"/README.md "$tmp"/LICENSE "$tmp"/THIRD_PARTY_NOTICES.md "$tmp"/crates "$output/"
fi
(cd "$output" && GIT_CEILING_DIRECTORIES=$(cd .. && pwd -P) git apply --no-index --whitespace=nowarn "$kit/gedk-atlas.patch")
test -f "$output/crates/gedk/src/audio_controls/mod.rs"
test -f "$output/crates/gedk-fx-audio/src/atlas/mod.rs"
printf '%s\n' "$revision" > "$output/.atlas-gedk"
