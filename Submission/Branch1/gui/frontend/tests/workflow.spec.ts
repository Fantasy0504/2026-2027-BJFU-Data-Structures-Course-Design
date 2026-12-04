import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Page } from '@playwright/test';
import { screenshots } from './screenshots';

const originalCompany = '样例星桥股份有限公司';
const editedCompany = '样例星桥（联调演示工作副本）';
const stockCode = 'demo_001';
const englishName = 'Demo Starbridge';

async function queryFirstPosition(page: Page, expectedCode: string) {
  await page.goto('/stocks?view=position');
  await page.getByLabel('顺序表位置', { exact: true }).fill('1');
  const response = page.waitForResponse(value => new URL(value.url()).pathname === '/api/stocks/position/1');
  await page.getByRole('button', { name: '查询股票', exact: true }).click();
  const body = await (await response).json();
  expect(body.metrics).toMatchObject({ stage: 1, exitCode: 0 });
  expect(body.data.code).toBe(expectedCode);
  await expect(page).toHaveURL(new RegExp(`/stocks/${expectedCode}$`));
  await expect(page.getByText(/第 1 关 · .* ms/)).toBeVisible();
}

async function searchForStarbridge(page: Page, matched: boolean) {
  await page.getByRole('link', { name: '股票查找实验室', exact: true }).click();
  await page.getByLabel('完整股票英文名', { exact: true }).fill(englishName);
  const response = page.waitForResponse(value => new URL(value.url()).pathname === '/api/search');
  await page.getByRole('button', { name: '运行查找', exact: true }).click();
  const body = await (await response).json();
  expect(body.metrics).toMatchObject({ stage: 4, exitCode: 0 });
  expect(body.data.matched).toBe(matched);
  if (matched) {
    await expect(page.getByRole('table', { name: '股票查找结果' }).getByText(englishName, { exact: true })).toBeVisible();
  } else {
    await expect(page.getByText('未找到匹配的股票。', { exact: true })).toBeVisible();
  }
  return body.data;
}

async function tradeInShanghai(page: Page, expectedTotal: number) {
  await page.goto('/trading?stage=12');
  await page.getByLabel('交易日期', { exact: true }).fill('2025-10-22');
  await page.getByLabel('城市', { exact: true }).fill('上海市');
  const response = page.waitForResponse(value => new URL(value.url()).pathname === '/api/trading');
  await page.getByRole('button', { name: '运行统计', exact: true }).click();
  const body = await (await response).json();
  expect(body.metrics).toMatchObject({ stage: 12, exitCode: 0 });
  expect(body.data.total).toBe(expectedTotal);
  await expect(page.getByRole('table', { name: '股票成交量结果' })).toBeVisible();
}

test('跨模块流程保留同一工作副本，并隔离课程图谱和问答', async ({ page, request }) => {
  await mkdir(screenshots, { recursive: true });
  expect((await request.post('/api/system/reset-data')).ok()).toBe(true);
  try {
    await queryFirstPosition(page, stockCode);
    await page.getByRole('button', { name: '修改公司全称', exact: true }).click();
    const editor = page.getByRole('dialog', { name: '修改公司全称' });
    await editor.getByLabel('公司全称', { exact: true }).fill(editedCompany);
    await editor.getByRole('button', { name: '保存修改', exact: true }).click();
    await expect(page.getByText(editedCompany, { exact: true }).first()).toBeVisible();
    await expect(page.getByText('已修改 样例星桥 的公司全称。', { exact: true })).toBeVisible();
    await page.screenshot({ path: resolve(screenshots, '21-flow-working-copy.png'), fullPage: true });

    const match = await searchForStarbridge(page, true);
    expect(match.items[0].companyName).toBe(editedCompany);
    await tradeInShanghai(page, 4);
    await queryFirstPosition(page, stockCode);
    await expect(page.getByText(editedCompany, { exact: true }).first()).toBeVisible();
    await page.getByRole('button', { name: '删除股票', exact: true }).click();
    await page.getByRole('dialog', { name: '删除股票' }).getByRole('button', { name: '确认删除', exact: true }).click();
    await expect(page.getByText('共 11 支股票', { exact: true })).toBeVisible();
    await searchForStarbridge(page, false);
    await tradeInShanghai(page, 3);
    await queryFirstPosition(page, 'demo_002');

    await page.getByRole('link', { name: '股票知识图谱', exact: true }).click();
    const rows = page.getByRole('table', { name: '关系明细' });
    await expect(rows.getByRole('button', { name: originalCompany, exact: true })).toBeVisible();
    await page.getByRole('link', { name: 'AI 智能问答', exact: true }).click();
    await page.getByRole('button', { name: '样例星桥的上市交易所和主营业务是什么？', exact: true }).click();
    await page.getByRole('button', { name: '发送问题', exact: true }).click();
    await expect(page.getByRole('button', { name: '查看依据 E2', exact: true })).toBeVisible();
    await expect(page.getByRole('button', { name: '查看依据 E9', exact: true })).toBeVisible();

    await page.getByRole('link', { name: '股票信息管理', exact: true }).click();
    await page.getByRole('button', { name: '恢复原始数据', exact: true }).click();
    const reset = page.getByRole('dialog', { name: '恢复原始数据' });
    await reset.getByRole('button', { name: '取消', exact: true }).click();
    await expect(page.getByText('共 11 支股票', { exact: true })).toBeVisible();
    await page.getByRole('button', { name: '恢复原始数据', exact: true }).click();
    await reset.getByRole('button', { name: '确认恢复', exact: true }).click();
    await expect(page.getByText('已恢复原始数据，共 12 支股票。', { exact: true })).toBeVisible();
    await expect(page.getByText('共 12 支股票', { exact: true })).toBeVisible();
    await page.screenshot({ path: resolve(screenshots, '22-flow-restored.png'), fullPage: true });
    const restored = await searchForStarbridge(page, true);
    expect(restored.items[0].companyName).toBe(originalCompany);
    await tradeInShanghai(page, 4);
  } finally {
    expect((await request.post('/api/system/reset-data')).ok()).toBe(true);
  }
});

test('位置查询完成前切换模块，迟到结果不改变当前页面', async ({ page }) => {
  let notifyStart!: () => void;
  let release!: () => void;
  const started = new Promise<void>(resolve => { notifyStart = resolve; });
  const waiting = new Promise<void>(resolve => { release = resolve; });
  await page.route('**/api/stocks/position/1?*', async route => {
    const response = await route.fetch();
    notifyStart();
    await waiting;
    await route.fulfill({ response });
  });
  try {
    await page.goto('/stocks?view=position');
    await page.getByLabel('顺序表位置', { exact: true }).fill('1');
    await page.getByRole('button', { name: '查询股票', exact: true }).click();
    await started;
    await page.getByRole('link', { name: '股票查找实验室', exact: true }).click();
    await expect(page.getByRole('heading', { name: '股票查找实验室', exact: true })).toBeVisible();
    const delayed = page.waitForResponse(value => new URL(value.url()).pathname === '/api/stocks/position/1');
    release();
    expect(await (await delayed).finished()).toBeNull();
    await page.evaluate(() => new Promise<void>(resolve => requestAnimationFrame(() => requestAnimationFrame(() => resolve()))));
    await expect(page).toHaveURL(/\/stocks\/search-lab$/);
  } finally {
    release();
  }
});
