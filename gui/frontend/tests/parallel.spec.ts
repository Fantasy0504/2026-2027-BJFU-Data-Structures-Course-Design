import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Locator, Page } from '@playwright/test';

import { screenshots } from './screenshots';
const count = new Intl.NumberFormat('zh-CN');

function results(page: Page) {
  return {
    cpu: page.getByRole('region', { name: '本机 CPU', exact: true }),
    archive: page.getByRole('region', { name: '昇腾 NPU 实机归档', exact: true }),
  };
}

function cpuResponse(page: Page, stage: number, tradeId: string) {
  return page.waitForResponse(response => {
    const url = new URL(response.url());
    return url.pathname === '/api/parallel' && url.searchParams.get('stage') === String(stage)
      && url.searchParams.get('tradeId') === tradeId;
  });
}

async function runCpu(page: Page, stage: number, tradeId: string) {
  const pending = cpuResponse(page, stage, tradeId);
  await page.getByRole('button', { name: '运行本机 CPU', exact: true }).click();
  const response = await pending;
  expect(response.ok()).toBe(true);
  const envelope = await response.json();
  expect(envelope).toMatchObject({
    success: true, data: { stage, tradeId: Number(tradeId), mode: 'local-cpu' }, metrics: { stage, exitCode: 0 },
  });
  expect(envelope.metrics.durationMs).toBeGreaterThan(0);
  await expect(results(page).cpu.getByText(count.format(envelope.metrics.durationMs) + ' ms', { exact: true })).toBeVisible();
  return envelope.data;
}

async function checkCourseExample(region: Locator) {
  for (const value of ['1,000', '20,407.2500', '20.40725000', '投资成功']) {
    await expect(region.getByText(value, { exact: true })).toBeVisible();
  }
}

test('顺序表用本机 CPU 实算，归档面板显示当前状态', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const errors: string[] = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.goto('/');
  await page.getByRole('link', { name: '并行计算分析', exact: true }).click();
  await expect(page).toHaveURL(/\/parallel$/);
  await expect(page.getByRole('heading', { name: '并行计算分析', exact: true })).toBeVisible();
  await expect(page.getByRole('radio', { name: '第 15 关 顺序表并行评估' })).toBeChecked();
  await expect(page.getByLabel('交易编号', { exact: true })).toHaveValue('900000001');
  const { cpu, archive } = results(page);

  await expect(archive.getByText('此分支未附带实机归档。', { exact: true })).toBeVisible();
  await expect(cpu.getByText('运行本机 CPU 后查看计算结果和耗时。', { exact: true })).toBeVisible();

  const data = await runCpu(page, 15, '900000001');
  expect(data.result).toMatchObject({ volumeShares: '1000', turnoverRaw: '204072500', prefixTrades: 4, paddedLeaves: null });
  await checkCourseExample(cpu);
  await expect(cpu.getByText('CPU 求和均值', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '12-parallel-sequential.png'), fullPage: true });
  expect(errors).toEqual([]);
});

test('二叉树展示前缀位次和补齐叶子，等于 VWAP 时保留原判定', async ({ page }) => {
  await page.goto('/');
  await page.getByRole('link', { name: '打开二叉树并行评估', exact: true }).click();
  await expect(page).toHaveURL(/\/parallel\?stage=16$/);
  await expect(page.getByRole('radio', { name: '第 16 关 二叉树并行评估' })).toBeChecked();
  const { cpu, archive } = results(page);
  await expect(archive.getByText('此分支未附带实机归档。', { exact: true })).toBeVisible();

  const data = await runCpu(page, 16, '900000001');
  expect(data.result).toMatchObject({ prefixTrades: 4, inputTrades: 11, paddedLeaves: 16 });
  await checkCourseExample(cpu);
  await expect(cpu.getByText('11', { exact: true })).toBeVisible();
  await expect(cpu.getByText('16', { exact: true })).toBeVisible();
  await expect(cpu.getByText('CPU 串行参考均值', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '13-parallel-tree.png'), fullPage: true });

  await page.getByLabel('交易编号', { exact: true }).fill('899999997');
  await expect(page.getByLabel('交易编号', { exact: true })).toHaveValue('899999997');
  const equal = await runCpu(page, 16, '899999997');
  expect(equal.result).toMatchObject({ decision: '投资失败', vwapUsd: '20.30000000' });
  await expect(cpu.getByText('投资失败', { exact: true })).toBeVisible();
  await expect(cpu.getByText('20.30000000', { exact: true })).toBeVisible();
  await page.setViewportSize({ width: 390, height: 844 });
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth)).toBe(true);
});

test('没有对应的交易或归档时显示真实状态，非法编号显示参数错误', async ({ page }) => {
  await page.goto('/parallel');
  const { cpu, archive } = results(page);
  await page.getByLabel('交易编号', { exact: true }).fill('-1');
  await expect(archive.getByText('此分支未附带实机归档。', { exact: true })).toBeVisible();
  const missing = await runCpu(page, 15, '-1');
  expect(missing).toMatchObject({ found: false, result: null });
  await expect(cpu.getByText('查找失败', { exact: true })).toBeVisible();
  await expect(cpu.getByText('累计成交量（股）', { exact: true })).toHaveCount(0);

  await page.getByLabel('交易编号', { exact: true }).fill('2147483648');
  const invalid = cpuResponse(page, 15, '2147483648');
  await page.getByRole('button', { name: '运行本机 CPU', exact: true }).click();
  expect((await invalid).status()).toBe(400);
  await expect(cpu.getByRole('alert')).toContainText('32 位有符号整数');
});
