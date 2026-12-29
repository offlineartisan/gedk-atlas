#!/usr/bin/env bash
# Build one Atlas source checkout without modifying its manifest or lockfile.
set -euo pipefail
kit=$(cd "$(dirname "$0")" && pwd)
plugin=$(cd "${1:?Usage: build.sh PLUGIN_DIRECTORY [OUTPUT_DIRECTORY]}" && pwd)
dest=${2:-"$plugin/dist"}
manifest="$plugin/Cargo.toml"
name=$(awk -F '"' '/^name = "/ { print $2; exit }' "$manifest")
version=$(awk -F '"' '/^version = "/ { print $2; exit }' "$manifest")
lib=$(awk -F '"' '/^name = "/ && ++n==2 { print $2; exit }' "$manifest")
[[ $name =~ ^atlas-[0-9]{3}-[a-z0-9-]+$ && $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ && $lib =~ ^[a-z0-9_]+$ ]] || {
  echo "Expected an individual Atlas plugin manifest in $plugin" >&2
  exit 1
}
case $(uname -s) in
  Linux) suffix=so ;;
  Darwin) suffix=dylib ;;
  *) echo "Please build on Linux or macOS." >&2; exit 1 ;;
esac
scratch=${ATLAS_SCRATCH:-"$HOME/scratch"}
mkdir -p "$scratch"
work=$(mktemp -d "$scratch/atlas-build.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
if [[ -n ${ATLAS_GEDK:-} ]]; then
  [[ -f "$ATLAS_GEDK/.atlas-gedk" ]] || { echo "Run prepare-gedk.sh first." >&2; exit 1; }
  gedk=$(cd "$ATLAS_GEDK" && pwd)
else
  bash "$kit/prepare-gedk.sh" "$work/gedk"
  gedk=$(cd "$work/gedk" && pwd)
fi
mkdir "$work/plugin"
cp -R "$plugin/src" "$work/plugin/"
if [[ -d "$plugin/authoring" ]]; then cp -R "$plugin/authoring" "$work/plugin/"; fi
GEDK_ROOT="$gedk" awk '
  BEGIN { root = ENVIRON["GEDK_ROOT"]; gsub(/\\/, "\\\\\\\\", root); gsub(/"/, "\\\\\"", root) }
  /^gedk-fx-audio = / { print "gedk-fx-audio = { path = \"" root "/crates/gedk-fx-audio\" }"; next }
  /^gedk = / { print "gedk = { path = \"" root "/crates/gedk\", default-features = false }"; next }
  { print }
' "$manifest" > "$work/plugin/Cargo.toml"
sed -e "s/@NAME@/$name/" -e "s/@VERSION@/$version/" "$kit/Cargo.lock.in" > "$work/plugin/Cargo.lock"
export CARGO_TARGET_DIR=${CARGO_TARGET_DIR:-"$work/target"}
export ATLAS_DEVICE_ID=$((10#${name:6:3}))
cargo build --locked --manifest-path "$work/plugin/Cargo.toml" --release --lib --no-default-features --features clap
binary="$CARGO_TARGET_DIR/release/lib$lib.$suffix"
mkdir -p "$dest"
out="$dest/$name.clap"
if [[ $suffix == so ]]; then
  install -m 755 "$binary" "$out"
else
  mkdir -p "$out/Contents/MacOS"
  install -m 755 "$binary" "$out/Contents/MacOS/$name"
  cat >"$out/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$name</string>
<key>CFBundleIdentifier</key><string>com.offlineartisan.$name</string>
<key>CFBundleName</key><string>$name</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
</dict></plist>
PLIST
  codesign --force --sign - --timestamp=none "$out"
  codesign --verify "$out"
fi
cp "$kit/FONT-LICENSES.txt" "$dest/"
printf 'Built %s\n' "$out"
