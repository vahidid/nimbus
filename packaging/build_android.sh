#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-0.3.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"
BUILD="$ROOT/build/android"
ANDROID_DIR="$ROOT/android"
PKG_CACHE="${BLOOD_PKG_CACHE:-$HOME/.cache/blood/v1/pkgs}"

mkdir -p "$DIST" "$BUILD/lib/arm64-v8a" "$BUILD/res" "$BUILD/apk_assets/art"

echo "==> Locking & fetching Blood dependencies for android/"
(cd "$ANDROID_DIR" && blood pkg lock && blood pkg fetch)

UI_DIR=""
UI_ANDROID_DIR=""
for m in "$PKG_CACHE"/*/package.blood; do
  [ -f "$m" ] || continue
  pname=$(grep -m1 -oE 'name:\s*"[^"]+"' "$m" | head -n1 | sed -E 's/name:\s*"([^"]+)"/\1/')
  if [ "$pname" = "ui" ]; then
    UI_DIR="$(dirname "$m")"
  elif [ "$pname" = "ui.android" ]; then
    UI_ANDROID_DIR="$(dirname "$m")"
  fi
done

if [ -z "$UI_DIR" ] || [ -z "$UI_ANDROID_DIR" ]; then
  echo "error: could not locate pkg/ui or pkg/ui/android in $PKG_CACHE" >&2
  exit 1
fi

echo "==> Staging Blood C23 Android host sources"
rm -rf "$ANDROID_DIR/staged_android" "$ANDROID_DIR/mac"
mkdir -p "$ANDROID_DIR/staged_android" "$ANDROID_DIR/mac"
cp "$UI_DIR/ui_host_abi.h" "$UI_DIR/ui_host_abi_gen.h" "$UI_DIR/ui_clips.h" "$UI_DIR/ui_icons.h" "$UI_DIR/ui_ime.h" "$ANDROID_DIR/"
cp "$UI_DIR/mac/ui_types.h" "$ANDROID_DIR/mac/"
cp "$UI_ANDROID_DIR/AndroidApp.h" "$ANDROID_DIR/staged_android/"
cp -R "$UI_ANDROID_DIR/host" "$ANDROID_DIR/staged_android/"

# Rename native_activity.c's ANativeActivity_onCreate so nimbus_android_bridge.c can wrap it cleanly.
{
  printf '#define ANativeActivity_onCreate nimbus_inner_ANativeActivity_onCreate\n'
  cat "$ANDROID_DIR/staged_android/host/native_activity.c"
} > "$ANDROID_DIR/staged_android/host/native_activity.c.tmp"
mv "$ANDROID_DIR/staged_android/host/native_activity.c.tmp" "$ANDROID_DIR/staged_android/host/native_activity.c"

echo "==> Building libnimbus.so (android-arm64)"
(cd "$ANDROID_DIR" && blood build nimbus_android.main --emit cdylib --target android-arm64 -o "$BUILD/lib/arm64-v8a/libnimbus.so")

NDK_NM="$(find "${ANDROID_NDK_HOME:-/nonexistent}" -name llvm-nm 2>/dev/null | head -n1 || true)"
if [ -n "$NDK_NM" ]; then
  echo "==> Checking exported symbols in libnimbus.so"
  "$NDK_NM" -D --defined-only "$BUILD/lib/arm64-v8a/libnimbus.so" | grep -E "ANativeActivity_onCreate|blood_android_|nimbus_android_bg_exec" || true
fi

echo "==> Preparing Android resources and Harry Potter APK assets"
rm -rf "$BUILD/res" "$BUILD/apk_assets"
mkdir -p "$BUILD/res" "$BUILD/apk_assets/art"
for d in mdpi hdpi xhdpi xxhdpi xxxhdpi; do
  mkdir -p "$BUILD/res/mipmap-$d"
  cp "$ROOT/assets/android/mipmap-$d/ic_launcher.png" "$BUILD/res/mipmap-$d/ic_launcher.png"
done
cp "$ROOT/assets/logo.png" "$BUILD/apk_assets/logo.png"
if [ -d "$ROOT/assets/art" ]; then
  cp "$ROOT/assets/art/"*.png "$BUILD/apk_assets/art/"
fi

SDK_ROOT="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}"
if [ -z "$SDK_ROOT" ]; then
  echo "error: ANDROID_SDK_ROOT or ANDROID_HOME is required to package APK" >&2
  exit 1
fi
BUILD_TOOLS="$(ls -d "$SDK_ROOT"/build-tools/* | sort -V | tail -n1)"
PLATFORM_JAR="$(ls -d "$SDK_ROOT"/platforms/android-* | sort -V | tail -n1)/android.jar"

VER_CODE="$(echo "$VERSION" | awk -F. '{printf "%d", ($1 * 10000) + ($2 * 100) + $3}')"
[ "$VER_CODE" -gt 0 ] 2>/dev/null || VER_CODE=3
sed -E "s/android:versionName=\"[^\"]+\"/android:versionName=\"$VERSION\"/; s/android:versionCode=\"[^\"]+\"/android:versionCode=\"$VER_CODE\"/" "$ANDROID_DIR/AndroidManifest.xml" > "$BUILD/AndroidManifest.xml"

"$BUILD_TOOLS/aapt2" compile --dir "$BUILD/res" -o "$BUILD/res.zip"
"$BUILD_TOOLS/aapt2" link \
  -o "$BUILD/nimbus-unsigned.apk" \
  -I "$PLATFORM_JAR" \
  --manifest "$BUILD/AndroidManifest.xml" \
  -A "$BUILD/apk_assets" \
  "$BUILD/res.zip" \
  --auto-add-overlay

(cd "$BUILD" && zip -q -r nimbus-unsigned.apk lib/arm64-v8a/libnimbus.so)
"$BUILD_TOOLS/zipalign" -f 4 "$BUILD/nimbus-unsigned.apk" "$BUILD/nimbus-aligned.apk"

KS="${ANDROID_KEYSTORE:-$BUILD/debug.keystore}"
KS_PASS="${ANDROID_KEYSTORE_PASS:-android}"
KS_ALIAS="${ANDROID_KEY_ALIAS:-androiddebugkey}"
if [ ! -f "$KS" ]; then
  keytool -genkeypair -v -keystore "$KS" -storepass "$KS_PASS" -alias "$KS_ALIAS" \
    -keypass "$KS_PASS" -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Nimbus,O=Nimbus,C=US"
fi

OUT_APK="$DIST/Nimbus-${VERSION}-android-arm64.apk"
"$BUILD_TOOLS/apksigner" sign \
  --ks "$KS" \
  --ks-pass "pass:$KS_PASS" \
  --ks-key-alias "$KS_ALIAS" \
  --key-pass "pass:$KS_PASS" \
  --out "$OUT_APK" \
  "$BUILD/nimbus-aligned.apk"

echo "==> Built $OUT_APK"
ls -lh "$OUT_APK"
