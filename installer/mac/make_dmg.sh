#!/usr/bin/env bash
# AURUM Master — macOS packaging
#   make_dmg.sh <artefacts dir (contains Standalone/ and VST3/)> <version> <output dir>
# Produces AURUM-Master-<version>-macOS.dmg containing:
#   * AURUM Master Installer.pkg  (installs the app to /Applications and the VST3 to
#                                  /Library/Audio/Plug-Ins/VST3)
#   * AURUM Master.app + AURUM Master.vst3 for manual drag-and-drop installation,
#     with Applications and VST3 folder shortcuts
# Binaries are ad-hoc signed. For public distribution sign with a Developer ID and notarize
# (see docs/INSTALLING.md).
set -euo pipefail
set -x

ART="$1"; VERSION="$2"; OUT="$3"
APP="$ART/Standalone/AURUM Master.app"
VST3="$ART/VST3/AURUM Master.vst3"
[ -d "$APP" ] || { echo "missing $APP"; exit 1; }
[ -d "$VST3" ] || { echo "missing $VST3"; exit 1; }

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

# ad-hoc signatures (required for Apple Silicon to load the binaries at all)
codesign --force --deep --sign - "$APP"
codesign --force --deep --sign - "$VST3"

# ---- installer package ----
ROOT="$WORK/root"
mkdir -p "$ROOT/Applications" "$ROOT/Library/Audio/Plug-Ins/VST3"
cp -R "$APP" "$ROOT/Applications/"
cp -R "$VST3" "$ROOT/Library/Audio/Plug-Ins/VST3/"
pkgbuild --analyze --root "$ROOT" "$WORK/components.plist"
# never relocate bundles to wherever an older copy happens to live
i=0
while /usr/libexec/PlistBuddy -c "Print :$i:RootRelativeBundlePath" "$WORK/components.plist" >/dev/null 2>&1; do
  /usr/libexec/PlistBuddy -c "Set :$i:BundleIsRelocatable false" "$WORK/components.plist" || true
  i=$((i + 1))
done
pkgbuild --root "$ROOT" --component-plist "$WORK/components.plist" \
         --identifier com.vfxaudio.aurummaster --version "$VERSION" --install-location / \
         "$WORK/AURUM Master Installer.pkg"

# ---- disk image ----
STAGE="$WORK/dmg"
mkdir -p "$STAGE"
cp "$WORK/AURUM Master Installer.pkg" "$STAGE/"
cp -R "$APP" "$STAGE/"
cp -R "$VST3" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
ln -s /Library/Audio/Plug-Ins/VST3 "$STAGE/VST3 Plug-Ins"
cat > "$STAGE/READ ME.txt" <<EOF
AURUM Master $VERSION

Easiest: double-click "AURUM Master Installer.pkg".

Manual install:
  * drag "AURUM Master.app" onto "Applications"
  * drag "AURUM Master.vst3" onto "VST3 Plug-Ins" (/Library/Audio/Plug-Ins/VST3)

This build is ad-hoc signed, not notarized. On first launch macOS may block it:
right-click the app > Open, or System Settings > Privacy & Security > Open Anyway.
EOF

DMG="$OUT/AURUM-Master-$VERSION-macOS.dmg"
rm -f "$DMG"
# hdiutil is known to fail intermittently on CI runners ("Resource busy"): retry
for attempt in 1 2 3 4 5; do
  if hdiutil create -volname "AURUM Master $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"; then break; fi
  echo "hdiutil failed (attempt $attempt), retrying"; sleep 5
  [ "$attempt" = 5 ] && exit 1
done
echo "created $DMG"
