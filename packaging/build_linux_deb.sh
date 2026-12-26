#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/.tmp/linux-build"
DIST_DIR="${ROOT_DIR}/dist"
PKG_DIR="${ROOT_DIR}/.tmp/deb-pkg"

mkdir -p "${BUILD_DIR}" "${DIST_DIR}"
rm -rf "${PKG_DIR}"

if [ -n "${SNAKE_PREBUILT_BIN_DIR:-}" ] && [ -x "${SNAKE_PREBUILT_BIN_DIR}/SnakeGame" ]; then
  echo "Using prebuilt Linux binary from ${SNAKE_PREBUILT_BIN_DIR}"
  BIN_SRC="${SNAKE_PREBUILT_BIN_DIR}/SnakeGame"
else
  CMAKE_SFML_ARGS=(-DUSE_BUNDLED_SFML_SRC=ON -DSFML_USE_SYSTEM_DEPS=OFF)
  if [ -n "${SNAKE_PREBUILT_SFML_DIR:-}" ]; then
    CMAKE_SFML_ARGS=(-DSNAKE_PREBUILT_SFML_DIR="${SNAKE_PREBUILT_SFML_DIR}")
  fi
  cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    "${CMAKE_SFML_ARGS[@]}"
  cmake --build "${BUILD_DIR}" -j"$(nproc)"
  "${BUILD_DIR}/snake_unit_tests"
  BIN_SRC="${BUILD_DIR}/SnakeGame"
fi

mkdir -p "${PKG_DIR}/DEBIAN" \
         "${PKG_DIR}/usr/local/bin" \
         "${PKG_DIR}/usr/local/share/snake-arena" \
         "${PKG_DIR}/usr/share/applications" \
         "${PKG_DIR}/usr/share/icons/hicolor/256x256/apps" \
         "${PKG_DIR}/usr/share/icons/hicolor/512x512/apps"

cp "${BIN_SRC}" "${PKG_DIR}/usr/local/share/snake-arena/SnakeGame"
cp -r "${ROOT_DIR}/assets" "${PKG_DIR}/usr/local/share/snake-arena/assets"
cp "${ROOT_DIR}/assets/icons/app_icon.png" "${PKG_DIR}/usr/share/icons/hicolor/256x256/apps/snake-arena.png"
cp "${ROOT_DIR}/assets/icons/app_icon_512.png" "${PKG_DIR}/usr/share/icons/hicolor/512x512/apps/snake-arena.png"

cat > "${PKG_DIR}/usr/local/bin/snake-arena" <<'EOF'
#!/usr/bin/env bash
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/snake-arena"
mkdir -p "${DATA_DIR}"
exec /usr/local/share/snake-arena/SnakeGame \
  --assets-dir /usr/local/share/snake-arena/assets \
  --data-dir "${DATA_DIR}" "$@"
EOF
chmod +x "${PKG_DIR}/usr/local/bin/snake-arena" "${PKG_DIR}/usr/local/share/snake-arena/SnakeGame"

cat > "${PKG_DIR}/usr/share/applications/snake-arena.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Snake Arena
Comment=Modern 2D Snake Game with LAN P2P Multiplayer
Exec=/usr/local/bin/snake-arena
Icon=snake-arena
Terminal=false
Categories=Game;ArcadeGame;
EOF

ARCH="$(dpkg --print-architecture)"
cat > "${PKG_DIR}/DEBIAN/control" <<EOF
Package: snake-arena
Version: 2.4.0
Section: games
Priority: optional
Architecture: ${ARCH}
Maintainer: Le Kien <https://github.com/lkienkle11>
Depends: libc6 (>= 2.31), libstdc++6 (>= 9), libx11-6, libxrandr2, libxcursor1, libxi6, libgl1, libudev1, libasound2 | libasound2t64
Description: Snake Arena 2D C++ SFML 3 Game with LAN P2P Multiplayer
 Modern 2D Snake Game built with C++17 and SFML 3.1.0 featuring i18n (vi/en),
 Hamiltonian-safe obstacle generation, and serverless P2P LAN multiplayer.
EOF

OUT_DEB="${DIST_DIR}/SnakeArena-2.4.0-linux-${ARCH}.deb"
dpkg-deb --build --root-owner-group "${PKG_DIR}" "${OUT_DEB}"
echo "Built Debian package: ${OUT_DEB}"
