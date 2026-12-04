import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Locator, Page } from '@playwright/test';

import { screenshots } from './screenshots';
const number = new Intl.NumberFormat('zh-CN');

function algorithm(page: Page, stage: number) {
  return page.getByRole('radio', { name: new RegExp(`第\\s*${stage}\\s*关`) });
}

function waitForTrading(page: Page, stage: number, filters: Record<string, string>, pageNumber = 1) {
  return page.waitForResponse(response => {
    const url = new URL(response.url());
    return url.pathname === '/api/trading'
      && url.searchParams.get('stage') === String(stage)
      && Number(url.searchParams.get('page') ?? 1) === pageNumber
      && Object.entries(filters).every(([key, value]) => url.searchParams.get(key) === value);
  });
}

async function runTrading(page: Page, stage: number, filters: Record<string, string>) {
  const pending = waitForTrading(page, stage, filters);
  await page.getByRole('button', { name: '运行统计', exact: true }).click();
  const response = await pending;
  expect(response.ok()).toBe(true);
  const result = await response.json();
  expect(result).toMatchObject({ success: true, data: { stage, query: filters }, metrics: { stage, exitCode: 0 } });
  expect(result.metrics.durationMs).toBeGreaterThanOrEqual(0);
  await expect(page.getByText(number.format(result.metrics.durationMs) + ' ms', { exact: true })).toBeVisible();
  return result.data;
}

async function checkCounters(page: Page, kcn: number, rmn: number) {
  const metrics = page.locator('.trading-metrics');
  await expect(metrics.locator('div').filter({ hasText: 'KCN' }).locator('dd')).toHaveText(number.format(kcn));
  await expect(metrics.locator('div').filter({ hasText: 'RMN' }).locator('dd')).toHaveText(number.format(rmn));
}

async function checkVolume(row: Locator, raw: string) {
  const volume = row.locator('.trading-volume .tabular-nums');
  await expect(volume).toContainText(raw.includes('.') ? '.' : /\d/);
  const displayed = await volume.innerText();
  expect(displayed.trim().replaceAll(',', '')).toBe(raw);
}

test('按日期和城市统计成交量，保留原排序与分页', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const scriptErrors: string[] = [];
  page.on('pageerror', error => scriptErrors.push(error.message));

  await page.goto('/');
  await page.getByRole('link', { name: '股票交易统计', exact: true }).click();
  await expect(page).toHaveURL(/\/trading$/);
  await expect(page.getByRole('heading', { name: '股票交易统计' })).toBeVisible();
  await expect(algorithm(page, 11)).toBeChecked();
  await expect(page.getByLabel('城市', { exact: true })).toHaveCount(0);
  await page.getByRole('button', { name: '填入课程样例' }).click();
  await expect(page.getByLabel('交易日期', { exact: true })).toHaveValue('2025-10-22');

  const insertion = await runTrading(page, 11, { date: '2025-10-22' });
  expect(insertion).toMatchObject({ order: 'ascending', total: 12, kcn: 39, rmn: 50 });
  await checkCounters(page, 39, 50);
  const stockTable = page.getByRole('table', { name: '股票成交量结果' });
  await expect(stockTable.getByRole('row')).toHaveCount(13);
  await checkVolume(stockTable.getByRole('row').nth(1), insertion.items[0].volumeText);
  await page.screenshot({ path: resolve(screenshots, '08-trading-insertion.png'), fullPage: true });

  await algorithm(page, 11).focus();
  await page.keyboard.press('ArrowRight');
  await expect(page).toHaveURL(/\/trading\?stage=12$/);
  await expect(page.getByLabel('行业编码', { exact: true })).toHaveCount(0);
  await page.getByLabel('城市', { exact: true }).fill('上海 市');
  const invalid = waitForTrading(page, 12, { date: '2025-10-22', city: '上海 市' });
  await page.getByRole('button', { name: '运行统计', exact: true }).click();
  expect((await invalid).status()).toBe(400);
  await expect(page.getByRole('alert')).toContainText('城市');
  await page.getByLabel('城市', { exact: true }).fill('上海市');
  const quick = await runTrading(page, 12, { date: '2025-10-22', city: '上海市' });
  expect(quick).toMatchObject({ order: 'ascending', total: 4, kcn: 7, rmn: 12 });
  await checkCounters(page, 7, 12);
  await expect(stockTable.getByRole('cell', { name: '上海市', exact: true })).toHaveCount(4);
  await checkVolume(stockTable.getByRole('row').nth(1), quick.items[0].volumeText);
  await page.screenshot({ path: resolve(screenshots, '09-trading-city.png'), fullPage: true });

  const firstStock = stockTable.getByRole('link').first();
  await expect(firstStock).toHaveAttribute('href', `/stocks/${quick.items[0].stock.code}`);
  await firstStock.click();
  await expect(page).toHaveURL(/\/stocks\/demo_[0-9]+$/);
  expect(scriptErrors).toEqual([]);
});

test('堆排序显示降序前三名及无匹配时的空结果', async ({ page }) => {
  await page.goto('/trading?stage=13');
  await expect(algorithm(page, 13)).toBeChecked();
  await page.getByRole('button', { name: '填入课程样例' }).click();
  await expect(page.getByLabel('行业编码', { exact: true })).toHaveValue('C32');
  const heap = await runTrading(page, 13, { date: '2025-10-22', industryCode: 'C32' });
  expect(heap).toMatchObject({ order: 'descending', total: 3, kcn: 3, rmn: 7 });
  await checkCounters(page, 3, 7);
  const rows = page.getByRole('table', { name: '股票成交量结果' }).getByRole('row');
  await expect(rows).toHaveCount(4);
  for (const [index, item] of heap.items.entries()) {
    expect(item.rank).toBe(index + 1);
    expect(item.volumeText).toMatch(/^\d+$/);
    await expect(rows.nth(index + 1)).toContainText(item.stock.code);
    await checkVolume(rows.nth(index + 1), item.volumeText);
  }
  await expect(page.getByRole('navigation', { name: '成交量结果分页' })).toHaveCount(0);
  await page.screenshot({ path: resolve(screenshots, '10-trading-top-three.png'), fullPage: true });

  await page.getByLabel('行业编码', { exact: true }).fill('C18');
  const missing = await runTrading(page, 13, { date: '2025-10-22', industryCode: 'C18' });
  expect(missing).toMatchObject({ total: 0, kcn: 0, rmn: 0 });
  await expect(rows).toHaveCount(0);
  await checkCounters(page, 0, 0);
});

test('归并排序保留每日总量顺序，显示零计数的空结果', async ({ page }) => {
  await page.goto('/');
  await page.getByRole('link', { name: '打开归并排序' }).click();
  await expect(page).toHaveURL(/\/trading\?stage=14$/);
  await expect(algorithm(page, 14)).toBeChecked();
  await expect(page.getByLabel('交易日期', { exact: true })).toHaveCount(0);
  await expect(page.getByLabel('城市', { exact: true })).toHaveCount(0);
  await page.getByRole('button', { name: '填入课程样例' }).click();
  const daily = await runTrading(page, 14, { industryCode: 'C36' });
  expect(daily).toMatchObject({ mode: 'daily', order: 'ascending', total: 45, kcn: 191, rmn: 251 });
  await checkCounters(page, 191, 251);
  const table = page.getByRole('table', { name: '行业日汇总结果' });
  await expect(table.getByRole('columnheader', { name: '当日总成交量' })).toBeVisible();
  const dates = daily.items.map((item: { date: string }) => item.date);
  await expect(table.getByRole('rowheader')).toHaveText(dates);
  await checkVolume(table.getByRole('row').nth(1), daily.items[0].volumeText);
  await page.screenshot({ path: resolve(screenshots, '11-trading-daily.png'), fullPage: true });
  await page.setViewportSize({ width: 390, height: 844 });
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth)).toBe(true);

  const pending = waitForTrading(page, 14, { industryCode: 'C36' }, 2);
  await page.getByRole('navigation', { name: '成交量结果分页' }).getByRole('button', { name: '下一页' }).click();
  const nextPage = (await (await pending).json()).data;
  expect(nextPage.page).toBe(2);
  await expect(table.getByRole('rowheader').first()).toHaveText(nextPage.items[0].date);

  await page.getByLabel('行业编码', { exact: true }).fill('C3');
  const empty = await runTrading(page, 14, { industryCode: 'C3' });
  expect(empty).toMatchObject({ total: 0, kcn: 0, rmn: 0, items: [] });
  await checkCounters(page, 0, 0);
  await expect(page.getByText('所选条件下没有成交量记录。', { exact: true })).toBeVisible();
  await expect(table).toHaveCount(0);
});
