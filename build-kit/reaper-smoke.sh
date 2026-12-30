#!/usr/bin/env bash
# Run reaper-smoke.sh <suite-bundle.vst3 | root of individual plugin directories> NEW_DIR
set -euo pipefail
host=$(readlink -f "$(command -v reaper)")
script=$(cd "$(dirname "$0")" && pwd)
source=$(realpath "$1")
mkdir "$2"
export ATLAS_DIR=$(realpath "$2")
export HOME="$ATLAS_DIR"
export XDG_CONFIG_HOME="$HOME/config" XDG_RUNTIME_DIR="$HOME/run" XDG_CACHE_HOME="$HOME/cache" XDG_DATA_HOME="$HOME/data" GDK_BACKEND=x11 JACK_NO_START_SERVER=1 PIPEWIRE_REMOTE=atlas-none
unset WAYLAND_DISPLAY SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS DISPLAY XAUTHORITY
mkdir -p "$XDG_CONFIG_HOME/REAPER" "$XDG_RUNTIME_DIR" "$HOME/.vst3"
chmod 700 "$XDG_RUNTIME_DIR"
if [[ $source == *.vst3 ]]; then
  ln -s "$source" "$HOME/.vst3/"
else
  targets=("$source"/atlas-[0-9][0-9][0-9]-*/*.vst3)
  [[ ${#targets[@]} = 150 ]] || { echo 'Expected 150 individual VST3 bundles' >&2; exit 1; }
  ln -s "${targets[@]}" "$HOME/.vst3/"
fi
exec xvfb-run -a -s '-screen 0 1300x800x24' python3 "$script/host.py" "$host"
