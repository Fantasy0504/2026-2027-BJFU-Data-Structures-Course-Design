import { defineConfig } from '@playwright/test';

const port = process.env.GUI_BACKEND_PORT || '8080';
const baseURL = `http://127.0.0.1:${port}`;
const qaMode = process.env.GUI_QA_TEST_MODE || 'stub';
const providerPort = Number(process.env.GUI_QA_STUB_PORT || '8091');
const provider = `http://127.0.0.1:${providerPort}`;
const server = {
  command: 'bash ../scripts/run.sh start --work-dir ../build/playwright/runtime',
  url: `${baseURL}/api/health`,
  reuseExistingServer: false,
  timeout: 25_000,
  env: qaMode === 'live' ? undefined : {
    LLM_BASE_URL: qaMode === 'missing' ? '' : `${provider}/v1`,
    LLM_API_KEY: qaMode === 'missing' ? '' : 'gui-qa-loopback-test-only',
    LLM_MODEL: qaMode === 'missing' ? '' : 'gui-qa-fixture',
  },
};

export default defineConfig({
  testDir: './tests',
  fullyParallel: false,
  workers: 1,
  timeout: 60_000,
  reporter: 'list',
  use: {
    baseURL,
    channel: 'chrome',
    viewport: { width: 1440, height: 1040 },
    locale: 'zh-CN',
    colorScheme: 'light',
    launchOptions: { executablePath: process.env.GUI_CHROME_PATH },
  },
  webServer: qaMode === 'stub' ? [{
    command: `python3 -B ../tests/qa_provider.py --port ${providerPort}`,
    url: `${provider}/health`,
    reuseExistingServer: false,
    timeout: 10_000,
  }, server] : server,
});
