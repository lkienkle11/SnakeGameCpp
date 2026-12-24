import { defineConfig } from '@playwright/test';

export default defineConfig({
  testDir: '.',
  timeout: 90_000,
  workers: 1,
  reporter: [['list']],
  outputDir: './artifacts/test-results',
  use: {
    viewport: { width: 1120, height: 700 },
    launchOptions: {
      executablePath: 'C:\\Users\\ADMIN\\AppData\\Local\\ms-playwright\\chromium-1255\\chrome-win64\\chrome.exe'
    },
    video: {
      mode: 'on',
      size: { width: 1120, height: 700 }
    },
    screenshot: 'on',
    trace: 'off'
  }
});
