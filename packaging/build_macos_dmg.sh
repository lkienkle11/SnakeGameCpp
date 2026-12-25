#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/.tmp/macos-build"
DIST_DIR="${ROOT_DIR}/dist"
APP_DIR="${ROOT_DIR}/.tmp/SnakeArena.app"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"
rm -rf "${APP_DIR}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DUSE_BUNDLED_SFML_SRC=ON \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
cmake --build "${BUILD_DIR}" -j"$(sysctl -n hw.ncpu)"

"${BUILD_DIR}/snake_unit_tests"

mkdir -p "${APP_DIR}/Contents/MacOS" \
         "${APP_DIR}/Contents/Resources"

cp "${BUILD_DIR}/SnakeGame" "${APP_DIR}/Contents/MacOS/SnakeGameBin"
cp -r "${ROOT_DIR}/assets" "${APP_DIR}/Contents/Resources/assets"

# Build macOS .icns icon from 512x512 PNG via sips + iconutil
ICONSET_DIR="${ROOT_DIR}/.tmp/SnakeArena.iconset"
rm -rf "${ICONSET_DIR}"
mkdir -p "${ICONSET_DIR}"
SRC_ICON="${ROOT_DIR}/assets/icons/app_icon_512.png"
sips -z 16 16     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_16x16.png" >/dev/null
sips -z 32 32     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_16x16@2x.png" >/dev/null
sips -z 32 32     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_32x32.png" >/dev/null
sips -z 64 64     "${SRC_ICON}" --out "${ICONSET_DIR}/icon_32x32@2x.png" >/dev/null
sips -z 128 128   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_128x128.png" >/dev/null
sips -z 256 256   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_128x128@2x.png" >/dev/null
sips -z 256 256   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_256x256.png" >/dev/null
sips -z 512 512   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_256x256@2x.png" >/dev/null
sips -z 512 512   "${SRC_ICON}" --out "${ICONSET_DIR}/icon_512x512.png" >/dev/null
iconutil -c icns "${ICONSET_DIR}" -o "${APP_DIR}/Contents/Resources/SnakeArena.icns"

cat > "${APP_DIR}/Contents/MacOS/SnakeArena" <<'EOF'
#!/usr/bin/env bash
DIR="$(cd "$(dirname "$0")" && pwd)"
RES="$(cd "${DIR}/../Resources" && pwd)"
DATA_DIR="${HOME}/Library/Application Support/SnakeArena"
mkdir -p "${DATA_DIR}"
exec "${DIR}/SnakeGameBin" --assets-dir "${RES}/assets" --data-dir "${DATA_DIR}" "$@"
EOF
chmod +x "${APP_DIR}/Contents/MacOS/SnakeArena" "${APP_DIR}/Contents/MacOS/SnakeGameBin"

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
  <string>1.1.0</string>
  <key>CFBundleShortVersionString</key>
  <string>1.1.0</string>
  <key>CFBundleExecutable</key>
  <string>SnakeArena</string>
  <key>CFBundleIconFile</key>
  <string>SnakeArena</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
EOF

OUT_DMG="${DIST_DIR}/SnakeArena-1.1.0-macos26-arm64.dmg"
rm -f "${OUT_DMG}"
hdiutil create -volname "Snake Arena 1.1.0" -srcfolder "${APP_DIR}" -ov -format UDZO "${OUT_DMG}"
echo "Built macOS DMG: ${OUT_DMG}"
