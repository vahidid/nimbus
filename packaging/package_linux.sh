#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-0.1.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"
BIN="${2:-$ROOT/nimbus}"
ARCH_RAW="$(uname -m)"

case "$ARCH_RAW" in
  x86_64|amd64) DEB_ARCH="amd64"; PKG_ARCH="x86_64" ;;
  aarch64|arm64) DEB_ARCH="arm64"; PKG_ARCH="arm64" ;;
  *) echo "error: unsupported arch $ARCH_RAW" >&2; exit 1 ;;
esac

if [ ! -x "$BIN" ]; then
  echo "error: binary not found or not executable: $BIN" >&2
  exit 1
fi

DEB_ROOT="$DIST/deb_stage"
TAR_ROOT="$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}"
rm -rf "$DEB_ROOT" "$TAR_ROOT" "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.deb" "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.tar.gz"

mkdir -p \
  "$DEB_ROOT/DEBIAN" \
  "$DEB_ROOT/usr/bin" \
  "$DEB_ROOT/usr/share/nimbus" \
  "$DEB_ROOT/usr/share/applications" \
  "$DEB_ROOT/usr/share/icons/hicolor/512x512/apps" \
  "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps"

cp "$BIN" "$DEB_ROOT/usr/bin/nimbus"
chmod 755 "$DEB_ROOT/usr/bin/nimbus"
cp "$ROOT/assets/logo.png" "$DEB_ROOT/usr/share/nimbus/logo.png"
if [ -d "$ROOT/assets/art" ]; then
  cp -R "$ROOT/assets/art" "$DEB_ROOT/usr/share/nimbus/art"
fi
cp "$ROOT/oauth.example.json" "$DEB_ROOT/usr/share/nimbus/oauth.example.json"
cp "$ROOT/assets/linux/nimbus-512.png" "$DEB_ROOT/usr/share/icons/hicolor/512x512/apps/nimbus.png"
cp "$ROOT/assets/linux/nimbus-256.png" "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps/nimbus.png"

cat > "$DEB_ROOT/usr/share/applications/nimbus.desktop" <<EOF
[Desktop Entry]
Name=Nimbus
GenericName=Cloud File Manager
Comment=Native GPU cloud file manager for Google Drive & Telegram
Exec=/usr/bin/nimbus
Icon=nimbus
Terminal=false
Type=Application
Categories=Utility;Network;FileTools;
StartupNotify=true
EOF

cat > "$DEB_ROOT/DEBIAN/control" <<EOF
Package: nimbus
Version: ${VERSION}
Section: utils
Priority: optional
Architecture: ${DEB_ARCH}
Maintainer: Vahid Hasani <vahidhasani09@gmail.com>
Description: Native GPU cloud file manager for Google Drive and Telegram
 Nimbus unifies Google Drive, Telegram Cloud Storage, and a Local SQLite Vault
 in one fast GPU-accelerated desktop app written in Blood.
EOF

dpkg-deb --build --root-owner-group "$DEB_ROOT" "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.deb"
rm -rf "$DEB_ROOT"

mkdir -p "$TAR_ROOT/assets"
cp "$BIN" "$TAR_ROOT/nimbus"
chmod 755 "$TAR_ROOT/nimbus"
cp "$ROOT/assets/logo.png" "$TAR_ROOT/assets/logo.png"
if [ -d "$ROOT/assets/art" ]; then
  cp -R "$ROOT/assets/art" "$TAR_ROOT/assets/art"
fi
cp "$ROOT/assets/linux/nimbus-512.png" "$TAR_ROOT/assets/nimbus-512.png"
cp "$ROOT/oauth.example.json" "$TAR_ROOT/oauth.example.json"
cp "$ROOT/LICENSE" "$ROOT/README.md" "$TAR_ROOT/"

cat > "$TAR_ROOT/install.sh" <<'EOF'
#!/usr/bin/env sh
set -eu
DIR="$(cd "$(dirname "$0")" && pwd)"
PREFIX="${PREFIX:-$HOME/.local}"
mkdir -p "$PREFIX/bin" "$PREFIX/share/nimbus" "$PREFIX/share/applications" "$PREFIX/share/icons/hicolor/512x512/apps"
install -m 755 "$DIR/nimbus" "$PREFIX/bin/nimbus"
install -m 644 "$DIR/assets/logo.png" "$PREFIX/share/nimbus/logo.png"
if [ -d "$DIR/assets/art" ]; then
  rm -rf "$PREFIX/share/nimbus/art"
  cp -R "$DIR/assets/art" "$PREFIX/share/nimbus/art"
fi
install -m 644 "$DIR/oauth.example.json" "$PREFIX/share/nimbus/oauth.example.json"
install -m 644 "$DIR/assets/nimbus-512.png" "$PREFIX/share/icons/hicolor/512x512/apps/nimbus.png"
cat > "$PREFIX/share/applications/nimbus.desktop" <<DESK
[Desktop Entry]
Name=Nimbus
Comment=Native GPU cloud file manager for Google Drive & Telegram
Exec=$PREFIX/bin/nimbus
Icon=nimbus
Terminal=false
Type=Application
Categories=Utility;Network;FileTools;
DESK
echo "Installed Nimbus to $PREFIX/bin/nimbus"
EOF
chmod +x "$TAR_ROOT/install.sh"

tar -C "$DIST" -czf "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.tar.gz" "Nimbus-${VERSION}-linux-${PKG_ARCH}"
rm -rf "$TAR_ROOT"

ls -lh "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.deb" "$DIST/Nimbus-${VERSION}-linux-${PKG_ARCH}.tar.gz"
