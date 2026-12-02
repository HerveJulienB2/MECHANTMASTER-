#!/bin/bash
# Installe (ou met a jour) Mechant Master pour macOS, sans passer par le navigateur.
set -euo pipefail
URL="https://github.com/HerveJulienB2/MECHANTMASTER-/releases/download/latest/MechantMaster-macOS.zip"
DEST="$HOME/Library/Audio/Plug-Ins/VST3"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "Telechargement..."
curl -fsSL -o "$TMP/mm.zip" "$URL"
ditto -x -k "$TMP/mm.zip" "$TMP/x"

mkdir -p "$DEST"
rm -rf "$DEST/Mechant Master.vst3"
ditto "$TMP/x/Mechant Master.vst3" "$DEST/Mechant Master.vst3"

# le plugin n'est pas notarie par Apple : on retire la quarantaine et on re-signe localement
xattr -cr "$DEST/Mechant Master.vst3"
codesign --force --deep --sign - "$DEST/Mechant Master.vst3" 2>/dev/null
codesign --verify --deep --strict "$DEST/Mechant Master.vst3"

echo "Installe dans $DEST/Mechant Master.vst3"
echo "Dans Ableton : Reglages > Plug-ins > Rescanner."
