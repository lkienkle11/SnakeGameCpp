# Snake Arena — C++2D & SFML 3.1.0

Modern 2D Snake game written in C++17 with **SFML 3.1.0**, featuring single-player modes, serverless LAN/WiFi P2P multiplayer, Hamiltonian-safe obstacle generation, full UTF-8 rendering, real-time `setting.json` persistence, procedural audio, and Playwright E2E verification.

## Features
- **Single Player**:
  - Timed (`By Level` or `Custom mm:ss` up to `99:99`) and Untimed modes
  - Normal food & Special food (bonus time scaling with snake & map level)
  - 3 snake speeds, 3 map sizes (`16×12`, `24×18`, `32×24`), and 3 map obstacle difficulties using a **Hamiltonian-cycle-preserving U-bend pruning algorithm** so the snake can always reach maximum length (`W×H − obstacles`)
  - Top-5 persistent leaderboard (`scores_1p.json`) with rank highlighting
- **2-Player LAN / WiFi P2P (Serverless)**:
  - Random 6-digit room creation & UDP LAN discovery
  - Join validation: room full (max 2), room not found / different network, high ping (`> 600ms`), and case-sensitive UTF-8 duplicate ingame name detection
  - Real-time ping display (`ms`), synchronized lobby match settings, live opponent spectating (`Quan sát đối phương`), and persistent `online_history.json`
- **Settings & Customization**:
  - Auto-saved real-time to `setting.json`
  - **Extensible i18n (`vi` / `en`)**: Switch live between Tiếng Việt (default) and English in Settings -> Display, backed by `assets/locales/*.json`
  - **Responsive Desktop Window**: Resizable from compact (`800×520`) to widescreen/maximized (`1440×900+`) with proportional UI scaling and dynamic arena expansion
  - UTF-8 ingame name validation (`>= 3` non-space chars, no leading/trailing spaces)
  - 4 independent procedural audio volume sliders, 30/60 FPS selector, score HUD position, food shape, color presets + hex input, and interactive keyboard remapping modal
- **Cross-Platform & Automated Release v1.0.0**:
  - Targets **Windows 7+** (`_WIN32_WINNT=0x0601`), **Ubuntu 20.04+**, and **macOS 15**
  - Packaging scripts in `packaging/` (`build_windows.ps1`, `build_linux_deb.sh`, `build_macos_dmg.sh`) and automated GitHub Actions release workflow in `.github/workflows/release.yml` creating `.exe`, `.deb`, and `.dmg` on push to `main`!
- **Multithreading**:
  - Dedicated P2P UDP networking & RTT heartbeat thread (`P2PManager`)
  - Optional HTTP/Canvas test bridge thread (`--test-bridge <port>`) for automated Playwright E2E testing & video capture

## Build & Run
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
.\build\SnakeGame.exe
```

## Tests
- **C++ Unit & Integration Tests (`doctest`)**:
  ```powershell
  .\build\snake_unit_tests.exe
  ```
- **Playwright E2E Tests (Video + Frame Capture against live `SnakeGame.exe`)**:
  ```powershell
  npx playwright test --config=tests/playwright/playwright.config.mjs
  ```
