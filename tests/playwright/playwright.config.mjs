import { defineConfig } from '@playwright/test';
import fs from 'node:fs';

const localWinChrome = 'C:\\Users\\ADMIN\\AppData\\Local\\ms-playwright\\chromium-1255\\chrome-win64\\chrome.exe';

export default defineConfig({
  testDir: '.',
  timeout: 90_000,
  workers: 1,
  reporter: [['list']],
  outputDir: './artifacts/test-results',
  use: {
    viewport: { width: 1120, height: 700 },
    launchOptions: fs.existsSync(localWinChrome) ? { executablePath: localWinChrome } : {},
    video: {
      mode: 'on',
      size: { width: 1120, height: 700 }
    },
    screenshot: 'on',
    trace: 'off'
  }
});
