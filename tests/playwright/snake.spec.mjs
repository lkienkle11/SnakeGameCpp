import { test, expect } from '@playwright/test';
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const EXE = path.join(ROOT, 'build', process.platform === 'win32' ? 'SnakeGame.exe' : 'SnakeGame');
const ASSETS = path.join(ROOT, 'assets');
const ARTIFACTS_DIR = path.join(ROOT, 'tests', 'playwright', 'artifacts');

function sleep(ms) {
  return new Promise(r => setTimeout(r, ms));
}

async function waitForBridge(port) {
  for (let i = 0; i < 60; i++) {
    try {
      const resp = await fetch(`http://127.0.0.1:${port}/state`);
      if (resp.ok) return;
    } catch {}
    await sleep(100);
  }
  throw new Error(`Bridge on port ${port} did not become ready`);
}

function launchGameInstance(port, dataDir, discPort = 54088, extraArgs = []) {
  fs.mkdirSync(dataDir, { recursive: true });
  const proc = spawn(
    EXE,
    [
      '--test-bridge', String(port),
      '--headless',
      '--data-dir', dataDir,
      '--assets-dir', ASSETS,
      '--discovery-port', String(discPort),
      ...extraArgs
    ],
    { cwd: ROOT, stdio: 'ignore' }
  );
  return proc;
}

async function getState(page) {
  return await page.evaluate(async () => {
    const r = await fetch('/state');
    return await r.json();
  });
}

async function waitForScreen(page, expectedScreen, timeoutMs = 8000) {
  const start = Date.now();
  while (Date.now() - start < timeoutMs) {
    const st = await getState(page);
    if (st.screen === expectedScreen) return st;
    await sleep(80);
  }
  const finalSt = await getState(page);
  throw new Error(`Expected screen ${expectedScreen}, got ${finalSt.screen}`);
}

async function clickCanvas(page, x, y) {
  await page.mouse.move(x, y);
  await sleep(60);
  await page.mouse.down();
  await sleep(80);
  await page.mouse.up();
  await sleep(160);
}

test.describe('Snake Arena C++ SFML 3 E2E Verification', () => {
  test.beforeAll(() => {
    fs.mkdirSync(ARTIFACTS_DIR, { recursive: true });
  });

  test('1. Menu, About, Realtime Settings JSON, UTF-8 Name & Keybind Dialog', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run1');
    fs.rmSync(dataDir, { recursive: true, force: true });
    const port = 18101;
    const proc = launchGameInstance(port, dataDir);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      // First-time launch with no setting.json MUST show EnterName immediately!
      await waitForScreen(page, 'EnterName');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '00-first-launch-enter-name.png') });
      await page.evaluate(() => window.sendUtf8Text('Player1'));
      await sleep(100);
      await clickCanvas(page, 560, 398); // Tiếp tục
      await waitForScreen(page, 'MainMenu');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '01-main-menu.png') });

      // Click "Thông tin chi tiết" (button 3 at x=560, y=353)
      await clickCanvas(page, 560, 353);
      await waitForScreen(page, 'About');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '02-about.png') });

      // Click "Quay lại" (x=331, y=483)
      await clickCanvas(page, 331, 483);
      await waitForScreen(page, 'MainMenu');

      // Click "Cài đặt" (button 2 at x=560, y=283)
      await clickCanvas(page, 560, 283);
      await waitForScreen(page, 'Settings');

      // Focus ingame name input (x=300, y=302), select all via Ctrl+A, delete selection via Backspace, and inject UTF-8 foreign name
      await clickCanvas(page, 300, 302);
      await page.keyboard.press('Control+KeyA');
      await sleep(80);
      await page.keyboard.press('Backspace');
      await sleep(80);
      await page.evaluate(() => window.sendUtf8Text('Lê Kiên 桜'));
      await sleep(250);

      const settingPath = path.join(dataDir, 'setting.json');
      expect(fs.existsSync(settingPath)).toBeTruthy();
      let saved = JSON.parse(fs.readFileSync(settingPath, 'utf8'));
      expect(saved.ingameName).toBe('Lê Kiên 桜');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '03-settings-profile-audio.png') });

      // Switch to Tab 2 "Hiển thị" (x=378, y=213)
      await clickCanvas(page, 378, 213);
      await sleep(150);
      // Open FPS dropdown (x=750, y=282) and pick 60 FPS (x=750, y=358)
      await clickCanvas(page, 750, 282);
      await clickCanvas(page, 750, 358);
      await sleep(200);
      saved = JSON.parse(fs.readFileSync(settingPath, 'utf8'));
      expect(saved.visual.targetFps).toBe(60);

      // Open Language dropdown (r4 at y=454..494, center x=750, y=474) -> pick English (2nd item at y=550)
      await clickCanvas(page, 750, 474);
      await clickCanvas(page, 750, 550);
      await sleep(200);
      saved = JSON.parse(fs.readFileSync(settingPath, 'utf8'));
      expect(saved.language).toBe('en');
      const enState = await getState(page);
      expect(enState.language).toBe('en');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '04-settings-visual-en.png') });

      // Test responsive resizing (small 800x520 and large 1440x900)
      await page.setViewportSize({ width: 800, height: 520 });
      await page.evaluate(() => window.resizeGameWindow(800, 520));
      await sleep(250);
      const smallSt = await getState(page);
      expect(smallSt.windowW).toBe(800);
      expect(smallSt.windowH).toBe(520);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '04b-responsive-small-800x520.png') });

      await page.setViewportSize({ width: 1440, height: 900 });
      await page.evaluate(() => window.resizeGameWindow(1440, 900));
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '04c-responsive-large-1440x900.png') });

      // Restore 1120x700 and switch language back to Tiếng Việt (r4 at y=474 -> item 0 at y=518)
      await page.setViewportSize({ width: 1120, height: 700 });
      await page.evaluate(() => window.resizeGameWindow(1120, 700));
      await sleep(250);
      await clickCanvas(page, 750, 474);
      await clickCanvas(page, 750, 518);
      await sleep(200);

      // Switch to Tab 3 "Màu sắc" (x=560, y=213)
      await clickCanvas(page, 560, 213);
      await sleep(150);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '05-settings-colors.png') });

      // Switch to Tab 4 "Điều khiển" (x=742, y=213)
      await clickCanvas(page, 742, 213);
      await sleep(150);
      // Click Left key button (x=901, y=277) -> test duplicate ArrowDown conflict first -> Cancel -> re-open -> press KeyK -> Confirm
      await clickCanvas(page, 901, 277);
      await sleep(120);
      await page.keyboard.press('ArrowDown');
      await sleep(150);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '06a-keybind-conflict.png') });
      await clickCanvas(page, 448, 458); // Cancel restores original key
      await sleep(120);

      await clickCanvas(page, 901, 277);
      await sleep(120);
      await page.keyboard.press('KeyK');
      await sleep(150);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '06-keybind-dialog.png') });
      await clickCanvas(page, 672, 438); // Confirm
      await sleep(200);
      saved = JSON.parse(fs.readFileSync(settingPath, 'utf8'));
      expect(saved.controls.left.label).toBe('K');
      expect(saved.controls.pause.label).toBe('P');

      // Switch to Tab 5 "Hệ thống" (x=924, y=213)
      await clickCanvas(page, 924, 213);
      await sleep(150);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '06b-settings-system.png') });
    } finally {
      proc.kill();
    }
  });

  test('2. Single Player Timed + Special Food + Obstacles + Frame Capture + Leaderboard', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run2');
    fs.rmSync(dataDir, { recursive: true, force: true });
    fs.mkdirSync(dataDir, { recursive: true });

    // Pre-seed valid setting.json so Bắt đầu skips EnterName cleanly
    fs.writeFileSync(
      path.join(dataDir, 'setting.json'),
      JSON.stringify({ ingameName: 'Lê Kiên', visual: { targetFps: 30 } })
    );

    const port = 18102;
    const proc = launchGameInstance(port, dataDir);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      await waitForScreen(page, 'MainMenu');

      // Click Bắt đầu (x=560, y=210) -> ModeSelect
      await clickCanvas(page, 560, 210);
      await waitForScreen(page, 'ModeSelect');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '07-mode-select.png') });

      // Click 1 người chơi (x=560, y=270) -> SingleTimeMode
      await clickCanvas(page, 560, 270);
      await waitForScreen(page, 'SingleTimeMode');

      // Click Có thời gian (x=560, y=266) -> SingleTimeSource
      await clickCanvas(page, 560, 266);
      await waitForScreen(page, 'SingleTimeSource');

      // Set Custom time 00:04 -> click mm (x=365, y=343)
      await clickCanvas(page, 365, 343);
      await page.keyboard.press('Backspace');
      await page.keyboard.press('Backspace');
      await page.keyboard.type('00');
      await clickCanvas(page, 475, 343);
      await page.keyboard.press('Backspace');
      await page.keyboard.press('Backspace');
      await page.keyboard.type('04');
      // Click Dùng thời gian Custom (x=660, y=343)
      await clickCanvas(page, 660, 343);
      await waitForScreen(page, 'SingleFoodMode');

      // Click Mồi đặc biệt (x=560, y=340)
      await clickCanvas(page, 560, 340);
      await waitForScreen(page, 'SingleSnakeLevel');

      // Click Trung bình (x=560, y=320)
      await clickCanvas(page, 560, 320);
      await waitForScreen(page, 'SingleMapSize');

      // Click Nhỏ 16x12 (x=560, y=255)
      await clickCanvas(page, 560, 255);
      await waitForScreen(page, 'SingleMapLevel');

      // Click Trung bình obstacles (x=560, y=320) -> SingleDelay!
      await clickCanvas(page, 560, 320);
      await waitForScreen(page, 'SingleDelay');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '07b-single-delay.png') });
      // Click Bắt đầu game (x=690, y=486) -> Gameplay1P!
      await clickCanvas(page, 690, 486);
      await waitForScreen(page, 'Gameplay1P');

      // Test Pause & Resume with shortcut P in 1P
      await page.keyboard.press('KeyP');
      await sleep(180);
      expect((await getState(page)).paused1P).toBeTruthy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '07c-gameplay-1p-paused.png') });
      await page.keyboard.press('KeyP');
      await sleep(150);
      expect((await getState(page)).paused1P).toBeFalsy();

      // Drive snake with arrow keys & capture per-frame screenshots!
      await page.keyboard.press('ArrowUp');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '08-gameplay-1p-frame1.png') });
      await page.keyboard.press('ArrowLeft');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '09-gameplay-1p-frame2.png') });
      await page.keyboard.press('ArrowDown');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '10-gameplay-1p-frame3.png') });

      // Wait for crash or 4s timeout -> SingleResult
      await waitForScreen(page, 'SingleResult', 8000);
      await sleep(200);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '11-single-result.png') });

      const resultState = await getState(page);
      const scoresFile = path.join(dataDir, 'scores_1p.json');
      if (resultState.score === 0) {
        // 0-point runs must NOT be persisted to scores_1p.json
        expect(fs.existsSync(scoresFile)).toBeFalsy();
      } else {
        expect(fs.existsSync(scoresFile)).toBeTruthy();
      }
    } finally {
      proc.kill();
    }
  });

  test('3. Two-Player P2P LAN Room, Errors, Lobby Sync, Gameplay, Spectate, and History', async ({ browser }) => {
    const dataDirHost = path.join(ROOT, '.tmp', 'e2e_p2p_host');
    const dataDirGuest = path.join(ROOT, '.tmp', 'e2e_p2p_guest');
    fs.rmSync(dataDirHost, { recursive: true, force: true });
    fs.rmSync(dataDirGuest, { recursive: true, force: true });
    fs.mkdirSync(dataDirHost, { recursive: true });
    fs.mkdirSync(dataDirGuest, { recursive: true });

    fs.writeFileSync(path.join(dataDirHost, 'setting.json'), JSON.stringify({ ingameName: 'Lê Kiên' }));
    fs.writeFileSync(path.join(dataDirGuest, 'setting.json'), JSON.stringify({ ingameName: '桜ちゃん' }));

    const portHost = 18103;
    const portGuest = 18104;
    const procHost = launchGameInstance(portHost, dataDirHost, 54091);
    const procGuest = launchGameInstance(portGuest, dataDirGuest, 54091);

    const ctxHost = await browser.newContext({ viewport: { width: 1120, height: 700 } });
    const ctxGuest = await browser.newContext({
      viewport: { width: 1120, height: 700 },
      recordVideo: { dir: path.join(ARTIFACTS_DIR, 'p2p-guest-video'), size: { width: 1120, height: 700 } }
    });
    const pageHost = await ctxHost.newPage();
    const pageGuest = await ctxGuest.newPage();

    try {
      await Promise.all([waitForBridge(portHost), waitForBridge(portGuest)]);
      await Promise.all([
        pageHost.goto(`http://127.0.0.1:${portHost}/`),
        pageGuest.goto(`http://127.0.0.1:${portGuest}/`)
      ]);

      // Host creates room
      await clickCanvas(pageHost, 560, 210); // Bắt đầu
      await waitForScreen(pageHost, 'ModeSelect');
      await clickCanvas(pageHost, 560, 344); // 2 người chơi
      await waitForScreen(pageHost, 'MultiMenu');
      await clickCanvas(pageHost, 560, 280); // Tạo phòng
      const hostLobby = await waitForScreen(pageHost, 'MultiLobby');
      const roomCode = hostLobby.roomCode;
      expect(roomCode).toMatch(/^\d{6}$/);

      // Guest navigates to Gia nhập phòng
      await clickCanvas(pageGuest, 560, 210);
      await waitForScreen(pageGuest, 'ModeSelect');
      await clickCanvas(pageGuest, 560, 344);
      await waitForScreen(pageGuest, 'MultiMenu');
      await clickCanvas(pageGuest, 560, 355);
      await waitForScreen(pageGuest, 'MultiJoinCode');

      // Type room code and join
      await clickCanvas(pageGuest, 420, 276);
      await pageGuest.keyboard.type(roomCode);
      await sleep(100);
      await clickCanvas(pageGuest, 700, 459); // Vào phòng
      await waitForScreen(pageGuest, 'MultiLobby', 6000);

      // Verify host sees opponent connected
      await sleep(400);
      const stHost = await getState(pageHost);
      expect(stHost.opponentConnected).toBeTruthy();
      expect(stHost.opponentName).toBe('桜ちゃん');
      await pageHost.screenshot({ path: path.join(ARTIFACTS_DIR, '12-p2p-lobby-host.png') });
      await pageGuest.screenshot({ path: path.join(ARTIFACTS_DIR, '13-p2p-lobby-guest.png') });

      // Host opens Lobby Settings modal (x=880, y=94), picks Easy Snake speed (0.165s/step) & Large Map (32x24)
      await clickCanvas(pageHost, 928, 77);
      await sleep(150);
      await clickCanvas(pageHost, 578, 170);
      await clickCanvas(pageHost, 850, 210);
      await clickCanvas(pageHost, 578, 250);
      await clickCanvas(pageHost, 819, 605);
      await sleep(250);
      await clickCanvas(pageHost, 560, 620);
      await Promise.all([
        waitForScreen(pageHost, 'Gameplay2P', 6000),
        waitForScreen(pageGuest, 'Gameplay2P', 6000)
      ]);
      await sleep(250);
      await pageHost.screenshot({ path: path.join(ARTIFACTS_DIR, '14-gameplay-2p.png') });

      // Guest steers Right (default) across Large 32-wide map (~24 steps * 230ms = ~5.5s alive!),
      // while Host steers Up into top wall so Host crashes FIRST!
      await pageHost.keyboard.press('ArrowUp');
      for (let i = 0; i < 60; i++) {
        const hst = await getState(pageHost);
        if (hst.outcome !== 0) break;
        await sleep(100);
      }
      await sleep(200);
      await pageHost.screenshot({ path: path.join(ARTIFACTS_DIR, '15-p2p-crash-spectate-prompt.png') });

      // Click "Quan sát đối phương" (x=560, y=376) on Host while Guest is still alive!
      await clickCanvas(pageHost, 560, 376);
      await sleep(250);
      const specSt = await getState(pageHost);
      expect(specSt.spectating).toBeTruthy();
      await pageHost.screenshot({ path: path.join(ARTIFACTS_DIR, '16-p2p-spectating-opponent.png') });

      // Wait until Guest hits the right wall -> match end overlay & online_history.json
      for (let i = 0; i < 50; i++) {
        const gst = await getState(pageGuest);
        if (gst.outcome !== 0) break;
        await sleep(150);
      }
      await sleep(300);
      await pageHost.screenshot({ path: path.join(ARTIFACTS_DIR, '17-p2p-match-end.png') });

      // Click "Quay về" (x=560, y=420)
      await clickCanvas(pageHost, 560, 420);
      await Promise.all([
        waitForScreen(pageHost, 'MultiLobby', 6000),
        waitForScreen(pageGuest, 'MultiLobby', 6000)
      ]);

      expect(fs.existsSync(path.join(dataDirHost, 'online_history.json'))).toBeTruthy();
    } finally {
      await ctxHost.close();
      await ctxGuest.close();
      procHost.kill();
      procGuest.kill();
    }
  });

  test('4. Version History Scrollable Dialog (vi/en) & Background Update Checker', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run4');
    fs.rmSync(dataDir, { recursive: true, force: true });
    fs.mkdirSync(dataDir, { recursive: true });
    fs.writeFileSync(path.join(dataDir, 'setting.json'), JSON.stringify({
      ingameName: 'UpdateTester',
      language: 'vi'
    }));

    const mockServer = http.createServer((req, res) => {
      res.writeHead(200, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify({
        tag_name: 'v2.4.0',
        name: 'Snake Arena v2.4.0',
        body: '### Release v2.4.0\n- **Auto Updater** downloads & replaces directly without `manual steps`\n- Automatic data migration for old saves',
        html_url: 'https://github.com/lkienkle11/SnakeGameCpp/releases/tag/v2.4.0'
      }));
    });
    await new Promise((resolve) => mockServer.listen(0, '127.0.0.1', resolve));
    const mockPort = mockServer.address().port;

    const port = 18105;
    const proc = launchGameInstance(port, dataDir, 54094, [
      '--update-url', `http://127.0.0.1:${mockPort}/latest`
    ]);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      await waitForScreen(page, 'MainMenu');

      // Wait for background update check to auto-open Update dialog
      for (let i = 0; i < 40; i++) {
        const st = await getState(page);
        if (st.showUpdateModal) break;
        await sleep(100);
      }
      const stUpd = await getState(page);
      expect(stUpd.appVersion).toBe('2.3.0');
      expect(stUpd.updateAvailable).toBeTruthy();
      expect(stUpd.latestVersion).toBe('v2.4.0');
      expect(stUpd.showUpdateModal).toBeTruthy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '18-update-available-modal.png') });

      // Click "Để sau" (x=388, y=449)
      await clickCanvas(page, 388, 449);
      await sleep(200);
      expect((await getState(page)).showUpdateModal).toBeFalsy();

      // Open About ("Thông tin chi tiết", x=560, y=353)
      await clickCanvas(page, 560, 353);
      await waitForScreen(page, 'About');
      await sleep(200);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '19-about-with-update.png') });

      // Open Version History ("Thông tin phiên bản", x=506, y=483)
      await clickCanvas(page, 506, 483);
      await sleep(250);
      let vhState = await getState(page);
      expect(vhState.showVersionHistoryModal).toBeTruthy();

      // Scroll down inside the version list using mouse wheel & scroll down button
      await page.mouse.move(500, 320);
      await page.mouse.wheel(0, 240);
      await sleep(200);
      await clickCanvas(page, 344, 574); // ▼ button
      await sleep(200);
      vhState = await getState(page);
      expect(vhState.versionScrollY).toBeGreaterThan(0);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '20-version-history-modal-vi.png') });

      // Close modal ("Đóng", x=842, y=574) & Back to MainMenu ("Quay lại", x=331, y=483)
      await clickCanvas(page, 842, 574);
      await sleep(150);
      await clickCanvas(page, 331, 483);
      await waitForScreen(page, 'MainMenu');

      // Switch to English in Settings -> Display and verify English Version History
      await clickCanvas(page, 560, 283);
      await waitForScreen(page, 'Settings');
      await clickCanvas(page, 378, 213); // Display tab
      await sleep(150);
      await clickCanvas(page, 750, 474); // Language dropdown
      await sleep(150);
      await clickCanvas(page, 750, 550); // English option
      await sleep(200);
      expect((await getState(page)).language).toBe('en');

      // Back -> About -> Version History in English
      await clickCanvas(page, 188, 610);
      await waitForScreen(page, 'MainMenu');
      await clickCanvas(page, 560, 353);
      await waitForScreen(page, 'About');
      await clickCanvas(page, 506, 483);
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '21-version-history-modal-en.png') });
    } finally {
      proc.kill();
      await new Promise((resolve) => mockServer.close(resolve));
    }
  });

  test('5. Duplicate Keys Guard, 1P Crash Restore & Foreign Unicode Digits', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run5');
    fs.rmSync(dataDir, { recursive: true, force: true });
    fs.mkdirSync(dataDir, { recursive: true });

    fs.writeFileSync(path.join(dataDir, 'setting.json'), JSON.stringify({
      ingameName: 'RestoreTester',
      controls: {
        left: { keyCode: 71, label: 'Mũi tên trái' },
        right: { keyCode: 72, label: 'Mũi tên phải' },
        up: { keyCode: 74, label: 'Mũi tên xuống' },
        down: { keyCode: 74, label: 'Mũi tên xuống' },
        pause: { keyCode: 15, label: 'P' }
      },
      system: { restoreSinglePlayer: true }
    }));

    fs.writeFileSync(path.join(dataDir, 'session_1p.json'), JSON.stringify({
      savedAtIso: '2026-12-26 12:45:00',
      startedAtIso: '2026-12-26 12:44:00',
      paused: false,
      delayRemaining: 0,
      engineData: {
        config: {
          timeMode: 0, timeSource: 0, customMinutes: 2, customSeconds: 0,
          foodMode: 0, snakeLevel: 1, mapSize: 0, mapLevel: 0, seed: 42,
          startDelaySec: 3, pauseConfirmWaitSec: 0, reconnectWaitSec: 0
        },
        snake: [[5, 6], [4, 6], [3, 6], [2, 6]],
        currentDir: 3,
        fx: 10, fy: 6, hasFood: true,
        score: 350, stepAccum: 0.0, rem: 0.0, totalDur: 0.0, outcome: 0
      }
    }));

    const port = 18106;
    const proc = launchGameInstance(port, dataDir, 54095);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      await waitForScreen(page, 'MainMenu');
      await sleep(250);

      let st = await getState(page);
      expect(st.showRestore1PModal).toBeTruthy();
      expect(st.hasDuplicateControls).toBeTruthy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '22-restore-1p-modal.png') });

      await clickCanvas(page, 368, 433);
      await sleep(200);
      expect((await getState(page)).showRestore1PModal).toBeFalsy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '23-mainmenu-dup-warning.png') });

      await clickCanvas(page, 560, 210);
      await sleep(200);
      expect((await getState(page)).showDupKeysDialog).toBeTruthy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '24-dup-keys-guard-dialog.png') });

      await clickCanvas(page, 560, 433);
      await waitForScreen(page, 'Settings');
      await sleep(200);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '25-settings-controls-dup-triangles.png') });
    } finally {
      proc.kill();
    }
  });

  test('6. Responsive UI Breakpoints (Mobile 390x844 & Tablet 768x1024) + Version History Zero-Overlap', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run6_resp');
    fs.rmSync(dataDir, { recursive: true, force: true });
    fs.mkdirSync(dataDir, { recursive: true });
    fs.writeFileSync(path.join(dataDir, 'setting.json'), JSON.stringify({
      ingameName: 'ResponsiveTester',
      language: 'vi'
    }));

    const port = 18107;
    const proc = launchGameInstance(port, dataDir, 54096);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      await waitForScreen(page, 'MainMenu');

      // --- 1. Mobile Portrait (390x844) ---
      await page.setViewportSize({ width: 390, height: 844 });
      await page.evaluate(() => window.resizeGameWindow(390, 844));
      await sleep(300);
      const mobSt = await getState(page);
      expect(mobSt.windowW).toBe(390);
      expect(mobSt.windowH).toBe(844);
      expect(mobSt.deviceClass).toBe('mobile');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '26-mobile-menu.png') });

      // Click About on Mobile (card top~215.7, 3rd button "Thông tin chi tiết" center ~(195, 408))
      await clickCanvas(page, 195, 408);
      await waitForScreen(page, 'About');
      await sleep(200);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '27-mobile-about.png') });

      // Click Version History on Mobile ("Thông tin phiên bản" center ~(195, 530))
      await clickCanvas(page, 195, 530);
      await sleep(250);
      expect((await getState(page)).showVersionHistoryModal).toBeTruthy();
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '28-mobile-version-history.png') });

      // Close modal ("Đóng" at right foot ~(292, 724)) -> Back to MainMenu ("Quay lại" ~(195, 580))
      await clickCanvas(page, 292, 724);
      await sleep(150);
      expect((await getState(page)).showVersionHistoryModal).toBeFalsy();
      await clickCanvas(page, 195, 580);
      await waitForScreen(page, 'MainMenu');

      // Open Settings on Mobile ("Cài đặt" ~(195, 338))
      await clickCanvas(page, 195, 338);
      await waitForScreen(page, 'Settings');
      await sleep(200);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '29-mobile-settings.png') });

      // Back to MainMenu -> ModeSelect -> MultiMenu -> Create Room Lobby on Mobile
      await clickCanvas(page, 90, 760); // "Quay lại" at card bottom left (738..782)
      await waitForScreen(page, 'MainMenu');
      await clickCanvas(page, 195, 266); // "Bắt đầu"
      await waitForScreen(page, 'ModeSelect');
      await clickCanvas(page, 195, 415); // "2 người"
      await waitForScreen(page, 'MultiMenu');
      await clickCanvas(page, 195, 345); // "Tạo phòng"
      await waitForScreen(page, 'MultiLobby');
      await sleep(250);
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '30-mobile-lobby.png') });

      // --- 2. Portrait Tablet (768x1024) ---
      await page.setViewportSize({ width: 768, height: 1024 });
      await page.evaluate(() => window.resizeGameWindow(768, 1024));
      await sleep(300);
      const tabSt = await getState(page);
      expect(tabSt.windowW).toBe(768);
      expect(tabSt.windowH).toBe(1024);
      expect(tabSt.deviceClass).toBe('tablet');
      await page.screenshot({ path: path.join(ARTIFACTS_DIR, '31-tablet-lobby.png') });
    } finally {
      proc.kill();
    }
  });

  test('7. Single-Instance Enforcement & Renamed Binary Activation Signal', async ({ page }) => {
    const dataDir = path.join(ROOT, '.tmp', 'e2e_run7_single');
    fs.rmSync(dataDir, { recursive: true, force: true });
    fs.mkdirSync(dataDir, { recursive: true });
    fs.writeFileSync(path.join(dataDir, 'setting.json'), JSON.stringify({
      ingameName: 'SingleOwner',
      language: 'vi'
    }));

    const instKey = `E2E_SINGLE_${Date.now()}`;
    const port = 18108;
    const proc = launchGameInstance(port, dataDir, 54097, [
      '--enforce-single-instance', '--instance-key', instKey
    ]);

    const renamedExe = path.join(path.dirname(EXE), 'RenamedCustomSnake.exe');
    fs.copyFileSync(EXE, renamedExe);

    try {
      await waitForBridge(port);
      await page.goto(`http://127.0.0.1:${port}/`);
      await waitForScreen(page, 'MainMenu');
      expect((await getState(page)).windowActivationCount).toBe(0);

      // Launch renamed copy twice to simulate spam-clicking an app renamed by the user
      for (let attempt = 1; attempt <= 2; attempt++) {
        const exitCode = await new Promise((resolve, reject) => {
          const dup = spawn(
            renamedExe,
            ['--headless', '--data-dir', dataDir, '--assets-dir', ASSETS, '--enforce-single-instance', '--instance-key', instKey],
            { cwd: ROOT, stdio: 'ignore' }
          );
          const timer = setTimeout(() => {
            dup.kill();
            reject(new Error(`Duplicate renamed instance #${attempt} did not exit quickly`));
          }, 5000);
          dup.on('exit', (code) => {
            clearTimeout(timer);
            resolve(code);
          });
        });
        expect(exitCode).toBe(0);
      }

      // Wait briefly for primary loop to consume both IPC activation requests
      for (let i = 0; i < 30; i++) {
        if ((await getState(page)).windowActivationCount >= 2) break;
        await sleep(50);
      }
      expect((await getState(page)).windowActivationCount).toBeGreaterThanOrEqual(2);
    } finally {
      proc.kill();
      fs.rmSync(renamedExe, { force: true });
    }
  });
});
