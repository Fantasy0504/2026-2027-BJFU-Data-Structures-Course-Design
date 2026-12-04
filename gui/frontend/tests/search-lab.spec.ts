import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Page } from '@playwright/test';

import { screenshots } from './screenshots';
const endpoint = '/api/search';

const examples = [
  { stage: 4, asl: '6.50' },
  { stage: 5, asl: '3.08' },
  { stage: 6, asl: '3.33' },
  { stage: 7, asl: '2.58' },
  { stage: 8, asl: '14.33' },
  { stage: 9, asl: '1.00' },
  { stage: 10, asl: '1.00' },
];

function algorithm(page: Page, stage: number) {
  return page.getByRole('radio', { name: new RegExp(`第\\s*${stage}\\s*关`) });
}

function resultTable(page: Page) {
  return page.getByRole('table', { name: '股票查找结果' });
}

function expectQuery(page: Page, stage: number, query: string, index = 1) {
  return page.waitForResponse(response => {
    const url = new URL(response.url());
    return url.pathname === endpoint
      && url.searchParams.get('stage') === String(stage)
      && url.searchParams.get('q') === query
      && Number(url.searchParams.get('page') ?? 1) === index;
  });
}

test('七关原程序由查找实验室运行并展示 ASL、耗时与股票结果', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const scriptErrors: string[] = [];
  page.on('pageerror', error => scriptErrors.push(error.message));

  await page.goto('/');
  await expect(page.locator('article').filter({ hasText: 'Web 已接入算法' }).getByText('21', { exact: true })).toBeVisible();
  await page.getByRole('link', { name: '股票查找实验室', exact: true }).click();
  await expect(page).toHaveURL(/\/stocks\/search-lab$/);
  await expect(page.getByRole('heading', { name: '股票查找实验室', exact: true })).toBeVisible();
  await expect(page.getByRole('heading', { level: 1 })).toHaveCount(1);

  for (const { stage, asl } of examples) {
    await algorithm(page, stage).check();
    const prefix = stage === 8;
    const query = prefix ? 'Demo S' : 'Demo Starbridge';
    await page.getByLabel(prefix ? '股票英文名前缀' : '完整股票英文名', { exact: true }).fill(query);
    const response = expectQuery(page, stage, query);
    await page.getByRole('button', { name: '运行查找', exact: true }).click();
    const actual = await response;
    expect(actual.ok()).toBe(true);
    const envelope = await actual.json();
    expect(envelope.data.aslText).toBe(asl);
    expect(envelope.metrics.stage).toBe(stage);
    expect(envelope.metrics.durationMs).toBeGreaterThanOrEqual(0);
    await expect(page.getByText(asl, { exact: true })).toBeVisible();
    const displayedTime = new Intl.NumberFormat('zh-CN').format(envelope.metrics.durationMs) + ' ms';
    await expect(page.getByText(displayedTime, { exact: true })).toBeVisible();

    if (prefix) {
      const rows = resultTable(page).getByRole('row');
      await expect(rows).toHaveCount(5);
      await expect(rows.nth(1)).toContainText('Demo Silverbough');
      await expect(rows.nth(2)).toContainText('Demo Starbridge');
      await page.screenshot({ path: resolve(screenshots, '07-search-prefix.png'), fullPage: true });
    } else {
      await expect(resultTable(page).getByRole('row')).toHaveCount(2);
      await expect(resultTable(page).getByText('Demo Starbridge', { exact: true })).toBeVisible();
      if (stage === 4) {
        await page.screenshot({ path: resolve(screenshots, '06-search-exact.png'), fullPage: true });
      }
    }
  }
  const detail = resultTable(page).getByRole('link').first();
  await expect(detail).toHaveAttribute('href', /\/stocks\/demo_/);
  await detail.click();
  await expect(page).toHaveURL(/\/stocks\/demo_[0-9]+$/);
  expect(scriptErrors).toEqual([]);
});

test('字典树空前缀遍历全部课程股票并保持分页与顺序', async ({ page }) => {
  await page.goto('/stocks/search-lab?stage=8');
  await expect(algorithm(page, 8)).toBeChecked();
  await expect(page.getByRole('heading', { level: 1 })).toHaveCount(1);
  await expect(page.getByLabel('股票英文名前缀', { exact: true })).toHaveValue('');
  const nextResponse = expectQuery(page, 8, '');
  await page.getByRole('button', { name: '运行查找', exact: true }).click();
  const first = await (await nextResponse).json();
  expect(first.data).toMatchObject({ query: '', total: 12, matched: true, page: 1 });
  await expect(resultTable(page).getByRole('row')).toHaveCount(13);
  const firstName = first.data.items[0].englishName;
  await expect(resultTable(page).getByText(firstName, { exact: true })).toBeVisible();

});

test('精确查找保留尾部空格，未命中不显示 ASL 数值', async ({ page }) => {
  await page.goto('/stocks/search-lab?stage=4');
  const query = 'Demo Starbridge ';
  await page.getByLabel('完整股票英文名', { exact: true }).fill(query);
  const response = expectQuery(page, 4, query);
  await page.getByRole('button', { name: '运行查找', exact: true }).click();
  const envelope = await (await response).json();
  expect(envelope.success).toBe(true);
  expect(envelope.data).toMatchObject({ matched: false, asl: null, aslText: null, items: [], query });
  await expect(page.getByText('未找到匹配的股票。', { exact: true }).last()).toBeVisible();
  await expect(page.getByText('原程序未输出 ASL', { exact: true })).toBeVisible();
  await expect(resultTable(page)).toHaveCount(0);
  await expect(page.getByText(/\d+(\.\d+)?\s*ms/).first()).toBeVisible();
});
