#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-0.1.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"
APP="$DIST/Nimbus.app"
BIN="${2:-$ROOT/nimbus}"

if [ ! -x "$BIN" ]; then
  echo "error: binary not found or not executable: $BIN" >&2
  exit 1
fi

rm -rf "$APP" "$DIST/Nimbus-${VERSION}-macos-arm64.dmg" "$DIST/Nimbus-${VERSION}-macos-arm64.zip" "$DIST/dmg_stage"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"

cp "$BIN" "$APP/Contents/MacOS/nimbus"
chmod +x "$APP/Contents/MacOS/nimbus"
cp "$ROOT/assets/logo.png" "$APP/Contents/Resources/logo.png"
if [ -d "$ROOT/assets/art" ]; then
  cp -R "$ROOT/assets/art" "$APP/Contents/Resources/art"
fi
cp "$ROOT/assets/macos/Nimbus.icns" "$APP/Contents/Resources/Nimbus.icns"
cp "$ROOT/oauth.example.json" "$APP/Contents/Resources/oauth.example.json"
cp "$ROOT/LICENSE" "$APP/Contents/Resources/LICENSE"

cat > "$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key>
  <string>Nimbus</string>
  <key>CFBundleDisplayName</key>
  <string>Nimbus</string>
  <key>CFBundleIdentifier</key>
  <string>dev.nimbus.cloud</string>
  <key>CFBundleVersion</key>
  <string>${VERSION}</string>
  <key>CFBundleShortVersionString</key>
  <string>${VERSION}</string>
  <key>CFBundleExecutable</key>
  <string>nimbus</string>
  <key>CFBundleIconFile</key>
  <string>Nimbus.icns</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>LSMinimumSystemVersion</key>
  <string>15.0</string>
  <key>NSHighResolutionCapable</key>
  <true/>
  <key>NSPrincipalClass</key>
  <string>NSApplication</string>
</dict>
</plist>
EOF

echo "==> Ad-hoc signing Nimbus.app"
codesign --force --deep --sign - "$APP"

echo "==> Creating macOS DMG installer"
mkdir -p "$DIST/dmg_stage"
cp -R "$APP" "$DIST/dmg_stage/Nimbus.app"
ln -s /Applications "$DIST/dmg_stage/Applications"
hdiutil create \
  -volname "Nimbus ${VERSION}" \
  -srcfolder "$DIST/dmg_stage" \
  -ov -format UDZO \
  "$DIST/Nimbus-${VERSION}-macos-arm64.dmg"
rm -rf "$DIST/dmg_stage"

echo "==> Creating portable zip"
(cd "$DIST" && ditto -c -k --sequesterRsrc --keepParent "Nimbus.app" "Nimbus-${VERSION}-macos-arm64.zip")

ls -lh "$DIST/Nimbus-${VERSION}-macos-arm64.dmg" "$DIST/Nimbus-${VERSION}-macos-arm64.zip"
