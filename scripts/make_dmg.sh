#!/usr/bin/env bash
# Packages the built Standalone app, VST3 and AU into TubeStack-macOS.dmg.
# Run from the repository root after building (see README).
set -euo pipefail

ART="build/TubeStack_artefacts/Release"
STAGE="dmgroot"
rm -rf "$STAGE" TubeStack-macOS.dmg
mkdir -p "$STAGE/Plugins"

cp -R "$ART/Standalone/TubeStack.app" "$STAGE/"
[ -d "$ART/VST3/TubeStack.vst3" ]      && cp -R "$ART/VST3/TubeStack.vst3"      "$STAGE/Plugins/"
[ -d "$ART/AU/TubeStack.component" ]   && cp -R "$ART/AU/TubeStack.component"   "$STAGE/Plugins/"
ln -s /Applications "$STAGE/Applications"

cat > "$STAGE/READ ME FIRST.txt" << 'TXT'
Install
  1. Drag TubeStack.app to Applications.
  2. VST3:  copy Plugins/TubeStack.vst3       to  ~/Library/Audio/Plug-Ins/VST3
     AU:    copy Plugins/TubeStack.component  to  ~/Library/Audio/Plug-Ins/Components

This build is not notarized. If macOS says the app or plugin "can't be opened":
  Terminal:  xattr -cr /Applications/TubeStack.app ~/Library/Audio/Plug-Ins/VST3/TubeStack.vst3 ~/Library/Audio/Plug-Ins/Components/TubeStack.component
or right-click > Open the first time.

Standalone: Options > Audio/MIDI Settings, pick your interface, untick "Mute audio input". Use headphones.
TXT

# ad-hoc sign so Apple Silicon will run it (not a Developer ID signature)
for item in "$STAGE/TubeStack.app" "$STAGE"/Plugins/*; do
    [ -e "$item" ] && codesign --force --deep -s - "$item" || true
done

hdiutil create -volname "TubeStack" -srcfolder "$STAGE" -ov -format UDZO TubeStack-macOS.dmg
echo "Created TubeStack-macOS.dmg"
