#!/usr/bin/env bash
# Build both formats for the single device identified by the checkout.
set -euo pipefail
kit=$(cd "$(dirname "$0")" && pwd)
plugin=$(cd "${1:?Usage: build.sh PLUGIN_DIRECTORY [OUTPUT_DIRECTORY]}" && pwd)
dest=${2:-"$plugin/dist"}
name=$(awk -F '"' '/^name = "/ { print $2; exit }' "$plugin/Cargo.toml")
[[ $name =~ ^atlas-[0-9]{3}-[a-z0-9-]+$ ]] || { echo 'Expected an Atlas checkout' >&2; exit 1; }
scratch=${ATLAS_SCRATCH:-"$HOME/scratch"}
mkdir -p "$scratch" "$dest"
work=$(mktemp -d "$scratch/atlas-build.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
export ATLAS_ONLY=$((10#${name:6:3}))
for fmt in clap vst3; do
    python3 "$kit/batch.py" "$plugin" "$work" "$fmt"
    test ! -e "$dest/$name.$fmt" || { echo "Use an empty output directory" >&2; exit 1; }
    cp -R "$work/$fmt/$name/$name.$fmt" "$dest/"
done
cp "$kit"/{ADAPTER-NOTICES.md,FONT-LICENSES.txt} "$plugin"/{LICENSE,NOTICES.md} "$dest/"
