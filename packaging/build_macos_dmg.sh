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
