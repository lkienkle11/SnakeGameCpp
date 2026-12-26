# Snake Arena (`v2.4.0`)

Modern cross-platform 2D Snake game written in **C++17** with **SFML 3.1.0**, created by **Lê Kiên** (`https://github.com/lkienkle11/SnakeGameCpp`).

Features smooth 30/60 FPS rendering, Vietnamese & English localization (`vi` default), Hamiltonian-safe obstacle generation, serverless LAN/WiFi P2P 2-player battles, in-app scrollable Version History, background GitHub Release update checking, full UTF-8 input editing (`Ctrl+A/C/V/X` & selection), and automated Playwright E2E verification.

---

## Highlights & Game Modes

### Single Player (1P)
- **Timed & Untimed Modes**:
  - **Timed**: Choose **By Level** or **Custom (`mm:ss`, max `99:99`)**. Reach maximum snake length (`W×H − obstacles`) to win immediately, or score as much as possible before time expires.
  - **Untimed**: Survive obstacles and self-collisions to conquer the entire arena.
- **Food Types**:
  - **Normal Food**: Classic growth and points scaling by snake speed & map obstacle level (speed multiplier outweighs map bonus).
  - **Special Food**: Adds extra seconds in Timed mode (higher difficulty grants larger bonus time).
- **Hamiltonian-Safe Obstacles**:
  - Uses randomized spanning-tree Hamiltonian cycle generation + U-bend domino pruning (`MapGenerator`), guaranteeing 100% of generated maps have a closed Hamiltonian tour over all free tiles so players can always achieve maximum length.
- **Top-5 Leaderboard (`scores_1p.json`)**:
  - Persists top 5 scores (skipping `0`-score runs) and highlights the current run's rank inside or outside Top 5 (`...` + actual rank).

### Two Players — Serverless LAN / WiFi P2P (2P)
- **Pure Client-to-Client UDP**: Zero dedicated server required — works seamlessly across **Windows ↔ macOS ↔ Ubuntu Linux** on the same LAN or WiFi network (plus optional direct Host IP entry across subnets/VMs).
- **6-Digit Room Code**: Host creates a random 6-digit code; Guest enters the code with full validation:
  - Room full (`max 2 players`)
  - Room not found / unreachable across networks
  - Unstable link (`ping > 600 ms` rejected)
  - Case-sensitive UTF-8 duplicate ingame name rejection
- **Synchronized Lobby & Gameplay**:
  - Real-time ping (`ms`) display in lobby and bottom-left HUD outside the board
  - Read-only **Spectator Mode (`Quan sát đối phương`)** after crashing or timing out while the opponent is still alive
  - Match history persisted with timestamps to `online_history.json`

### Settings, HUD & App Details
- **First-Launch Name Prompt**: Prompts for a valid UTF-8 ingame name (`>= 3` non-space chars, no leading/trailing whitespace) if `setting.json` does not yet have one.
- **Real-Time Persistence (`setting.json`)**: Audio sliders (music, move, eat, crash), 30/60 FPS, score/timer corner (`TopRight` / `TopLeft`), food shape (`Circle` / `Square`), color presets + hex input, custom keybinds with confirmation dialog, and live language switching (`assets/locales/vi.json`, `assets/locales/en.json`).
- **HUD Outside Board Area**: Score, Timer, Opponent score, and Ping cards stay outside the playable grid in both 1P and 2P modes.
- **Version History & Background Update Checker**:
  - Click **Thông tin phiên bản / Version History** in *Game Details* for a scrollable, localized changelog (`assets/versions.json`).
  - Checks `https://api.github.com/repos/lkienkle11/SnakeGameCpp/releases/latest` asynchronously on startup and via **Check cập nhật / Check for Updates** without blocking the UI.
- **Multithreading**: Dedicated P2P UDP networking thread (`P2PManager`), async update-check worker thread (`UpdateChecker`), and optional HTTP/Canvas Playwright test bridge thread (`--test-bridge`).

---

## Download & Run Prebuilt Releases (`v2.4.0`)

Prebuilt binaries and installers for all three platforms are published automatically on [GitHub Releases](https://github.com/lkienkle11/SnakeGameCpp/releases/latest).

### Windows (Windows 7 SP1 / 10 / 11 — x64)
1. **Installer (Recommended)**: Download **`SnakeArena-2.4.0-win64-setup.exe`** and run the Setup Wizard (creates Start Menu & optional Desktop shortcuts, configures Windows Firewall UDP rules for LAN P2P when installed as administrator, and provides an uninstaller).
2. **Portable**: Alternatively, download **`SnakeArena-2.4.0-win64-portable.zip`**, extract into any folder, and run `SnakeGame.exe` (keep `assets/` next to `SnakeGame.exe`).
3. **Firewall / LAN P2P**: Allow `SnakeGame.exe` on **Private/Public networks** if Windows Defender Firewall prompts so UDP LAN discovery (`54000+` & multicast `239.255.77.88`) works across devices.
4. **Saved Data**: Stored alongside the executable (or `--data-dir <path>`) in `setting.json`, `scores_1p.json`, and `online_history.json`.

### macOS (Intel & Apple Silicon via Rosetta 2)
1. **Installer Wizard (`.pkg`)**: Download **`SnakeArena-2.4.0-macos-x86_64.pkg`** and double-click to install **Snake Arena.app** directly into `/Applications`.
2. **Disk Image (`.dmg`)**: Alternatively, download **`SnakeArena-2.4.0-macos-x86_64.dmg`**, open it, and drag **Snake Arena.app** onto the **Applications** shortcut inside the window.
3. **First Launch (Unsigned Open-Source Build)**: If macOS Gatekeeper warns that the app is from an unidentified developer:
   - Right-click **Snake Arena.app** → **Open** (or **System Settings → Privacy & Security → Open Anyway**), **or** run in Terminal:
     ```bash
     xattr -cr "/Applications/Snake Arena.app"
     ```
4. **Saved Data**: Automatically stored in `~/Library/Application Support/SnakeArena/` (`setting.json`, `scores_1p.json`, `online_history.json`).

### Linux (Ubuntu 20.04+ / Debian — `amd64` `.deb`)
1. Download **`SnakeArena-2.4.0-linux-amd64.deb`**.
2. Install via `apt` (automatically resolves runtime X11/GL/ALSA/udev libraries):
   ```bash
   sudo apt update
   sudo apt install ./SnakeArena-2.4.0-linux-amd64.deb
   ```
3. Launch **Snake Arena** from your desktop application menu or run `snake-arena` in a terminal.
4. **Firewall / LAN P2P**: If `ufw` is active, allow local UDP traffic between peers (e.g., `sudo ufw allow proto udp from 192.168.0.0/16`).
5. **Saved Data**: Stored in `${XDG_DATA_HOME:-$HOME/.local/share}/snake-arena/`.

---

## Build from Source

Requires **CMake >= 3.28** and a **C++17** compiler. On fresh machines without prebuilt SFML DLLs, CMake automatically fetches and statically builds **SFML 3.1.0** via `FetchContent` (`-DUSE_BUNDLED_SFML_SRC=ON`).

### Windows
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_BUNDLED_SFML_SRC=ON
cmake --build build -j 8
.\build\SnakeGame.exe
```
Or stage the Windows portable bundle + ZIP using the included MinGW toolchain/layout:
```powershell
powershell -ExecutionPolicy Bypass -File packaging\build_windows.ps1
```

### macOS (Xcode Command Line Tools / Clang)
```bash
xcode-select --install   # if not already installed
bash packaging/build_macos_dmg.sh
# Outputs dist/SnakeArena-1.1.0-macos26-arm64.dmg (and runs unit tests)
```
Or run directly from a CMake build:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DUSE_BUNDLED_SFML_SRC=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
cmake --build build -j"$(sysctl -n hw.ncpu)"
./build/SnakeGame
```

### Linux (Ubuntu 20.04 / 22.04 / 24.04)
Install build dependencies:
```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake ninja-build git dpkg-dev pkg-config curl ca-certificates \
  libx11-dev libxrandr-dev libxcursor-dev libxi-dev \
  libgl1-mesa-dev libudev-dev libasound2-dev
```
Build & package `.deb` (runs unit tests and bundles SFML + codecs statically):
```bash
bash packaging/build_linux_deb.sh
# Outputs dist/SnakeArena-1.1.0-linux-amd64.deb
```

---

## Testing
- **C++ Unit & Integration Tests (`doctest`)**:
  ```powershell
  .\build\snake_unit_tests.exe      # Windows
  ./build/snake_unit_tests          # Linux / macOS
  ```
- **Playwright E2E Verification (Video + Screenshot Capture via `--test-bridge`)**:
  ```powershell
  npx playwright test --config=tests/playwright/playwright.config.mjs
  ```
- **Cross-OS LAN P2P Headless Harness (`p2p_cross_peer`)**:
  Verify UDP LAN discovery and match synchronization between two OS instances:
  ```bash
  ./build/p2p_cross_peer host
  ./build/p2p_cross_peer guest <6-digit-code> [optional-host-ip]
  ```

---

## Version History
- **`v2.4.0`** (`2026-12-26`): Optimized cross-OS CI/CD build, test, and release pipeline speed with cached prebuilt static SFML 3.1.0 + codecs (`actions/cache@v4`), `ccache` on Linux, Inno Setup caching on Windows, PR concurrency cancellation, and zero-rebuild Stage 1 CI → Stage 2 CD binary reuse (`SNAKE_PREBUILT_SFML_DIR` / `SNAKE_PREBUILT_BIN_DIR`).
- **`v2.3.0`** (`2026-12-26`): Fixed Windows & Linux in-app auto-updater download/install/cleanup/relaunch (PowerShell UTF-8 BOM updater + Setup UAC fallback + old standalone exe removal on Windows; `setsid` double-fork + `_apt`-safe permissions + terminal/pkexec `.deb` install on Linux), and added strict cross-OS Single-Instance enforcement (independent of exe/app rename) that wakes, un-minimizes, unhides, and brings the existing window to front on repeated launches.
- **`v2.2.0`** (`2026-12-26`): Upgraded all UI screens, modals, settings tabs, 2P lobby/settings, and gameplay HUD with full responsive breakpoints for **Mobile (`< 600px`)**, **Tablet (`600–959px`)**, and **Desktop (`>= 960px`)**, and fixed Version History title/date overlap via bold-aware multi-line header wrapping.
- **`v2.1.0`** (`2026-12-26`): Added direct in-app auto-updater (downloads release installer/package, replaces the old app, and relaunches safely), automatic schema data migration preserving user data (`setting.json`, `scores_1p.json`, `online_history.json`, `session_1p.json`), Markdown-free Update modal notes preview, and 2P LAN P2P version mismatch guard.
- **`v2.0.0`** (`2026-12-26`): Added duplicate control-key prevention with red warning triangle badges, Pause shortcut & button for 1P/2P (with 10–180s confirmation wait in 2P), pre-game/post-pause/post-restore countdown Delay (`3/5/10/15s`), System tab for 1P unexpected-exit session restore, 2P disconnect reconnect wait (`60–600s`), left-aligned vertical scrollable 2P lobby info card, unique `roomUid` LAN collision disambiguation, and international Unicode decimal digit input validation.
- **`v1.3.0`** (`2026-12-25`): Fixed cross-OS update checking (`"body": null` JSON handling + `/releases/latest` redirect & git tag fallbacks), ensured automatic Update Available dialog shows immediately upon entering the game across menu screens, and added full GitHub Actions CI test pipeline (`ci.yml`: unit tests, 2-process P2P tests, Playwright E2E, `.deb` verification).
- **`v1.2.0`** (`2026-12-25`): Fixed cross-OS LAN P2P discovery across Windows Public Wi-Fi, macOS, and Linux via active Host multicast (`239.255.77.88`) + broadcast beaconing, UDP hole punching, 10s search timeout, physical-first LAN IP display (filtering `169.254.x.x` and deprioritizing virtual WSL/VMware NICs), macOS `NSLocalNetworkUsageDescription`, Windows Setup Firewall rules, and cleaned window title (`Snake Arena`) + 2P lobby cards.
- **`v1.1.0`** (`2026-12-25`): Added scrollable multi-language **Version History** modal, background non-blocking GitHub **Update Checker** + startup prompt, separated 1P/2P HUD & Ping cleanly outside the game board, removed redundant Settings autosave label, added app icons, dedicated 3-OS installers (`setup.exe`, `.pkg`/`.dmg`, `.deb`), and expanded Windows/macOS/Linux `README.md`.
- **`v1.0.0`** (`2026-12-25`): Initial cross-platform release with C++17 + SFML 3.1.0, Hamiltonian-safe obstacles, 1P & serverless P2P 2P modes, i18n (`vi`/`en`), UTF-8 input editing (`Ctrl+A/C/V/X` & selection), first-launch name prompt, and automated `.exe`/`.deb`/`.dmg` CI releases.

---

## Original Design Prompt
- **Notion Prompt**: https://app.notion.com/p/Prompt-thi-t-k-game-r-n-s-n-m-i-snake-440b898c625f804c984dc33346c5a413?source=copy_link

> **Note:** This design prompt is written in **Vietnamese** (`Tiếng Việt`). If you want to read or reuse it in another language (English, Japanese, Korean, etc.), export or copy the prompt content from Notion and paste it into an AI chatbot such as **ChatGPT** or **Gemini** to translate it into your language.

