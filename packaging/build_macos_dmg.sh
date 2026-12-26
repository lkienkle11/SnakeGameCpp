#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/.tmp/macos-build"
DIST_DIR="${ROOT_DIR}/dist"
DMG_STAGE="${ROOT_DIR}/.tmp/dmg-stage"
APP_DIR="${DMG_STAGE}/Snake Arena.app"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"
rm -rf "${DMG_STAGE}"

if [ -n "${SNAKE_PREBUILT_BIN_DIR:-}" ] && [ -x "${SNAKE_PREBUILT_BIN_DIR}/SnakeGame" ]; then
  echo "Using prebuilt macOS binary from ${SNAKE_PREBUILT_BIN_DIR}"
  BIN_SRC="${SNAKE_PREBUILT_BIN_DIR}/SnakeGame"
else
  CMAKE_SFML_ARGS=(-DUSE_BUNDLED_SFML_SRC=ON)
  if [ -n "${SNAKE_PREBUILT_SFML_DIR:-}" ]; then
    CMAKE_SFML_ARGS=(-DSNAKE_PREBUILT_SFML_DIR="${SNAKE_PREBUILT_SFML_DIR}")
  fi
  cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 \
    "${CMAKE_SFML_ARGS[@]}"
  cmake --build "${BUILD_DIR}" -j"$(sysctl -n hw.ncpu)"
  "${BUILD_DIR}/snake_unit_tests"
  BIN_SRC="${BUILD_DIR}/SnakeGame"
fi

mkdir -p "${APP_DIR}/Contents/MacOS" \
         "${APP_DIR}/Contents/Resources"

# Install native Mach-O binary directly as CFBundleExecutable (no bash wrapper)
cp "${BIN_SRC}" "${APP_DIR}/Contents/MacOS/SnakeArena"
chmod +x "${APP_DIR}/Contents/MacOS/SnakeArena"
cp -R "${ROOT_DIR}/assets" "${APP_DIR}/Contents/Resources/assets"

# Build complete macOS .icns iconset (16..1024px) via sips + iconutil
ICONSET_DIR="${ROOT_DIR}/.tmp/SnakeArena.iconset"
rm -rf "${ICONSET_DIR}"
mkdir -p "${ICONSET_DIR}"
SRC_ICON="${ROOT_DIR}/assets/icons/app_icon_512.png"
sips -s format png -z 16 16     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_16x16.png" >/dev/null
sips -s format png -z 32 32     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_16x16@2x.png" >/dev/null
sips -s format png -z 32 32     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_32x32.png" >/dev/null
sips -s format png -z 64 64     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_32x32@2x.png" >/dev/null
sips -s format png -z 128 128   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_128x128.png" >/dev/null
sips -s format png -z 256 256   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_128x128@2x.png" >/dev/null
sips -s format png -z 256 256   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_256x256.png" >/dev/null
sips -s format png -z 512 512   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_256x256@2x.png" >/dev/null
sips -s format png -z 512 512   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_512x512.png" >/dev/null
sips -s format png -z 1024 1024 "${SRC_ICON}" --out "${ICONSET_DIR}/icon_512x512@2x.png" >/dev/null
iconutil -c icns "${ICONSET_DIR}" -o "${APP_DIR}/Contents/Resources/SnakeArena.icns"
ls -lh "${APP_DIR}/Contents/Resources/SnakeArena.icns"

cat > "${APP_DIR}/Contents/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key>
  <string>Snake Arena</string>
  <key>CFBundleDisplayName</key>
  <string>Snake Arena</string>
  <key>CFBundleIdentifier</key>
  <string>com.lkienkle11.snakearena</string>
  <key>CFBundleVersion</key>
  <string>2.4.0</string>
  <key>CFBundleShortVersionString</key>
  <string>2.4.0</string>
  <key>CFBundleExecutable</key>
  <string>SnakeArena</string>
  <key>CFBundleIconFile</key>
  <string>SnakeArena</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>CFBundleInfoDictionaryVersion</key>
  <string>6.0</string>
  <key>NSLocalNetworkUsageDescription</key>
  <string>Snake Arena uses local LAN/WiFi networking to discover and play 2-player matches nearby.</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
EOF
plutil -lint "${APP_DIR}/Contents/Info.plist"

# Clear extended attributes, set bundle timestamp, and ad-hoc sign bundle last
xattr -cr "${APP_DIR}"
touch "${APP_DIR}"
codesign --force --deep --sign - "${APP_DIR}"
codesign --verify --deep --strict --verbose=2 "${APP_DIR}"

# Add Applications drag-and-drop shortcut alongside Snake Arena.app in DMG
ln -s /Applications "${DMG_STAGE}/Applications"

ARCH="$(uname -m)"
OUT_DMG="${DIST_DIR}/SnakeArena-2.4.0-macos-${ARCH}.dmg"
OUT_PKG="${DIST_DIR}/SnakeArena-2.4.0-macos-${ARCH}.pkg"
rm -f "${OUT_DMG}" "${OUT_PKG}"

hdiutil create -volname "Snake Arena 2.4.0" -srcfolder "${DMG_STAGE}" -fs HFS+ -ov -format UDZO "${OUT_DMG}"
echo "Built macOS DMG: ${OUT_DMG}"

pkgbuild \
  --component "${APP_DIR}" \
  --install-location "/Applications" \
  --identifier "com.lkienkle11.snakearena.pkg" \
  --version "2.4.0" \
  "${OUT_PKG}"
echo "Built macOS PKG Installer: ${OUT_PKG}"
