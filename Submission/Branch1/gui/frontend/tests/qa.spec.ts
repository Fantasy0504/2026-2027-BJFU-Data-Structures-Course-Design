import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Page } from '@playwright/test';
import { screenshots } from './screenshots';

const mode = process.env.GUI_QA_TEST_MODE || 'stub';
const attributes = '样例星桥的上市交易所和主营业务是什么？';
const count = '知识图谱收录了多少支股票？';

async function submit(page: Page, question: string) {
  await page.getByLabel('股票问题', { exact: true }).fill(question);
  const response = page.waitForResponse(value => new URL(value.url()).pathname === '/api/qa' && value.request().method() === 'POST',
    { timeout: mode === 'live' ? 130_000 : 10_000 });
  await page.getByRole('button', { name: '发送问题', exact: true }).click();
  return response;
}

async function verifyAttributes(page: Page) {
  const result = page.getByRole('region', { name: '问答结果' });
  await expect(result.getByText('模型生成', { exact: true })).toBeVisible();
  await expect(result.getByText(/上交所/)).toBeVisible();
  await expect(result.getByText(/工业光学与成像/)).toBeVisible();
  const evidence = page.getByRole('region', { name: '图谱依据' });
  await expect(evidence.getByText('上市于', { exact: true })).toBeVisible();
  await expect(evidence.getByText('主营业务为', { exact: true })).toBeVisible();
  const timings = page.getByRole('region', { name: '执行耗时' });
  await expect(timings.getByText('问答进程', { exact: true })).toBeVisible();
  await expect(timings.getByText('语义分析', { exact: true })).toBeVisible();
  await expect(timings.getByText('答案生成', { exact: true })).toBeVisible();
  await expect(timings.getByText('图谱检索', { exact: true })).toBeVisible();
}

if (mode === 'live') {
  test('使用现有后端配置执行真实 DeepSeek 问答并截图', async ({ page }) => {
    test.setTimeout(150_000);
    await mkdir(screenshots, { recursive: true });
    const external: string[] = [];
    page.on('request', request => { if (new URL(request.url()).hostname !== '127.0.0.1') external.push(request.url()); });
    await page.goto('/ai');
    await expect(page.getByText('后端配置已载入', { exact: true })).toBeVisible();
    const response = await submit(page, attributes);
    expect(response.ok()).toBe(true);
    const body = await response.json();
    expect(body.data.mode).toBe('model');
    expect(body.metrics).toMatchObject({ stage: 21, exitCode: 0 });
    expect(body.data.evidence.map(({ id }: { id: string }) => id)).toEqual(['E2', 'E9']);
    await verifyAttributes(page);
    expect(external).toEqual([]);
    await page.screenshot({ path: resolve(screenshots, '18-ai-qa-deepseek.png'), fullPage: true });
  });
} else if (mode === 'missing') {
  test('真实后端未配置密钥时显示缺失状态', async ({ page, request }) => {
    await mkdir(screenshots, { recursive: true });
    await page.goto('/ai');
    await expect(page.getByRole('alert')).toContainText('后端缺少 DeepSeek 配置');
    const response = await request.post('/api/qa', { data: { question: attributes } });
    expect(response.status()).toBe(503);
    expect((await response.json()).error.code).toBe('QA_CONFIG_MISSING');
    await page.getByRole('button', { name: attributes, exact: true }).click();
    await expect(page.getByRole('button', { name: '发送问题', exact: true })).toBeDisabled();
    await page.screenshot({ path: resolve(screenshots, '19-ai-qa-missing-config.png'), fullPage: true });
  });
} else {
  test('原 C++ 问答、可点击证据和实测阶段耗时', async ({ page }) => {
    const scriptErrors: string[] = [];
    page.on('pageerror', error => scriptErrors.push(error.message));
    await page.goto('/');
    await page.getByRole('link', { name: '打开AI 智能问答', exact: true }).click();
    await expect(page).toHaveURL(/\/ai$/);
    await expect(page.getByText('后端配置已载入', { exact: true })).toBeVisible();
    await page.getByRole('button', { name: attributes, exact: true }).click();
    await expect(page.getByLabel('股票问题', { exact: true })).toHaveValue(attributes);
    const response = await submit(page, attributes);
    const body = await response.json();
    expect(body.metrics).toMatchObject({ stage: 21, exitCode: 0 });
    expect(body.metrics.durationMs).toBeGreaterThanOrEqual(0);
    await verifyAttributes(page);
    await page.getByRole('button', { name: '查看依据 E2', exact: true }).click();
    await expect(page.locator('#qa-citation-E2')).toBeFocused();
    expect(scriptErrors).toEqual([]);
  });

  test('R1 计数引用对应课程股票集合，可展开并翻页', async ({ page }) => {
    await page.goto('/ai');
    const response = await submit(page, count);
    expect((await response.json()).data.result.stockCount).toBe(12);
    await page.getByRole('button', { name: '查看依据 R1', exact: true }).click();
    const results = page.getByRole('region', { name: '股票检索结果' });
    await expect(results).toBeFocused();
    await expect(results.getByText('共 12 支股票', { exact: true })).toBeVisible();
    await results.getByText('查看匹配股票及其依据', { exact: true }).click();
    const list = results.getByRole('list', { name: '匹配股票' });
    await expect(list.getByRole('listitem')).toHaveCount(10);
    const previous = await list.getByRole('listitem').first().textContent();
    await results.getByRole('button', { name: '下一页', exact: true }).click();
    await expect(list.getByRole('listitem').first()).not.toHaveText(previous!);
  });

  test('展示图谱保底、限流和无相关内容', async ({ page }) => {
    await mkdir(screenshots, { recursive: true });
    await page.goto('/ai');
    const fallback = await submit(page, '样例星桥的公司全称是什么？');
    expect((await fallback.json()).data.mode).toBe('fallback');
    const result = page.getByRole('region', { name: '问答结果' });
    await expect(result.getByText('图谱保底', { exact: true })).toBeVisible();
    await expect(result.getByText('答案生成失败，已使用图谱保底', { exact: true })).toBeVisible();
    await expect(page.getByRole('region', { name: '图谱依据' }).getByText(/样例星桥股份有限公司/)).toBeVisible();
    await page.screenshot({ path: resolve(screenshots, '20-ai-qa-fallback.png'), fullPage: true });

    const limited = await submit(page, '样例星桥在哪个交易所上市？（限流场景）');
    expect(limited.status()).toBe(429);
    await expect(result.getByRole('alert')).toContainText('模型服务限流');
    const unknown = await submit(page, '火星市有哪些股票？');
    expect((await unknown.json()).data.mode).toBe('no-content');
    await expect(result.getByText('知识图谱中无相关内容', { exact: true })).toBeVisible();
    await page.getByRole('button', { name: '切换深色主题' }).click();
    await page.setViewportSize({ width: 390, height: 844 });
    await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
    expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
  });
}
