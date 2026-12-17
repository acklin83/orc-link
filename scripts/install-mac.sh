#!/bin/sh
# Copies the built plug-ins into the user's plug-in folders, where DAWs and auval
# find them. Usage: scripts/install-mac.sh [build-dir]  (default: build)
set -eu
cd "$(dirname "$0")/.."
B="${1:-build}"
COMP="$HOME/Library/Audio/Plug-Ins/Components"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$COMP" "$VST3"
for p in "ORC Link" "ORC Link Bus"; do
  t=$(echo "$p" | tr -d ' ')
  for kind in AU VST3; do
    ext=component; dest="$COMP"
    [ "$kind" = VST3 ] && { ext=vst3; dest="$VST3"; }
    src="$B/${t}_artefacts/Release/$kind/$p.$ext"
    [ -d "$src" ] || { echo "missing: $src" >&2; exit 1; }
    rm -rf "$dest/$p.$ext"
    cp -R "$src" "$dest/"
    echo "installed: $dest/$p.$ext"
  done
done
