import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import { screenshots } from './screenshots';

test('浏览合成样例并打开股票管理、系统信息和问答页面', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const scriptErrors: string[] = [];
  page.on('pageerror', error => scriptErrors.push(error.message));

  const initial = await page.goto('/');
  expect(initial?.ok()).toBe(true);
  await expect(page.getByRole('heading', { name: '系统总览', exact: true })).toBeVisible();
  await expect(page.getByText('540', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '01-overview.png'), fullPage: true });
  await page.keyboard.press('Tab');
  await expect(page.getByRole('link', { name: '跳转到主内容' })).toBeFocused();

  await page.getByRole('link', { name: '股票信息管理', exact: true }).click();
  await expect(page.getByRole('heading', { name: '股票信息管理', exact: true })).toBeVisible();
  await expect(page.getByText('Demo Starbridge', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '02-stock-list.png'), fullPage: true });

  await page.getByLabel('城市', { exact: true }).selectOption('上海市');
  await page.getByLabel('行业', { exact: true }).selectOption('制造业');
  await page.getByLabel('交易所', { exact: true }).selectOption('上交所');
  const starbridge = page.getByRole('table', { name: '股票列表' }).getByRole('row', { name: /Demo Starbridge/ });
  await expect(starbridge.getByRole('cell', { name: '上海市', exact: true })).toBeVisible();
  await expect(starbridge.getByRole('cell', { name: '上交所', exact: true })).toBeVisible();
  await page.getByRole('button', { name: '清除筛选' }).click();

  await page.getByLabel('搜索股票').fill('Demo Sundrift');
  await expect(page.getByRole('table', { name: '股票列表' }).getByRole('row')).toHaveCount(2);
  await expect(page.getByText('Demo Sundrift', { exact: true })).toBeVisible();
  await page.getByRole('button', { name: '清除筛选' }).click();

  await page.getByRole('button', { name: '按位置查询', exact: true }).click();
  await page.getByLabel('顺序表位置').fill('2');
  await page.getByRole('button', { name: '查询股票', exact: true }).click();
  await expect(page).toHaveURL(/\/stocks\/demo_002$/);
  await expect(page.getByText('Demo Green Sail', { exact: true }).first()).toBeVisible();

  await page.goto('/stocks/demo_001');
  const chart = page.getByRole('figure', { name: '股票 K 线与成交量图' });
  await expect(chart).toBeVisible();
  const canvas = chart.locator('canvas').first();
  await expect(canvas).toBeVisible();
  await expect.poll(() => canvas.evaluate((element: HTMLCanvasElement) => {
    const context = element.getContext('2d');
    return context?.getImageData(0, 0, element.width, element.height).data
      .some((value, index) => index % 4 === 3 && value > 0) ?? false;
  })).toBe(true);
  await expect(page.getByRole('table', { name: '历史行情记录' })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '03-stock-history.png'), fullPage: true });
  await page.getByLabel('开始日期').fill('2025-10-21');
  await page.getByLabel('结束日期').fill('2025-10-22');
  await page.getByRole('button', { name: '筛选行情', exact: true }).click();
  const history = page.getByRole('table', { name: '历史行情记录' });
  await expect(history.getByRole('row')).toHaveCount(3);
  await expect(history.getByText('2025-10-22', { exact: true })).toBeVisible();

  await page.getByLabel('开始日期').fill('2025-09-10');
  await page.getByLabel('结束日期').fill('2025-09-12');
  await page.getByRole('button', { name: '筛选行情', exact: true }).click();
  await expect(page.getByText('所选日期范围内没有行情记录。', { exact: true })).toBeVisible();
  await page.goto('/system');
  await expect(page.getByRole('heading', { name: '系统信息', exact: true })).toBeVisible();
  await expect(page.getByText(/Mongoose/i).first()).toBeVisible();
  await expect(page.getByText('libcurl', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '04-system-info.png'), fullPage: true });
  await page.getByRole('button', { name: '切换深色主题' }).click();
  await expect(page.getByRole('button', { name: '切换浅色主题' })).toBeVisible();
  await page.reload();
  await expect(page.getByRole('button', { name: '切换浅色主题' })).toBeVisible();
  await expect(page.getByText('后端运行正常', { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '05-system-dark.png'), fullPage: true });
  await page.getByRole('link', { name: 'AI 智能问答' }).click();
  await expect(page.getByRole('heading', { name: 'AI 智能问答', exact: true })).toBeVisible();
  await expect(page.getByLabel('股票问题', { exact: true })).toBeVisible();
  await page.setViewportSize({ width: 1024, height: 768 });
  await page.goto('/stocks');
  await expect(page.getByRole('table', { name: '股票列表' })).toBeVisible();
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
  await page.setViewportSize({ width: 390, height: 844 });
  const stockTable = page.getByRole('region', { name: '股票列表表格' });
  expect(await stockTable.evaluate(element => element.scrollWidth > element.clientWidth)).toBe(true);
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
  expect(scriptErrors).toEqual([]);
});

test('公司全称修改、删除与二次确认恢复', async ({ page, request }) => {
  expect((await request.post('/api/system/reset-data')).ok()).toBe(true);
  try {
    await page.goto('/stocks/demo_001');
    await page.getByRole('button', { name: '修改公司全称' }).click();
    const editing = page.getByRole('dialog', { name: '修改公司全称' });
    await editing.getByLabel('公司全称').fill('样例星桥 Playwright 验收公司');
    await editing.getByRole('button', { name: '保存修改' }).click();
    await expect(editing).not.toBeVisible();
    await expect(page.getByText('样例星桥 Playwright 验收公司', { exact: true }).first()).toBeVisible();
    await page.reload();
    await expect(page.getByText('样例星桥 Playwright 验收公司', { exact: true }).first()).toBeVisible();

    await page.getByRole('button', { name: '删除股票', exact: true }).click();
    const deleting = page.getByRole('dialog', { name: '删除股票' });
    await deleting.getByRole('button', { name: '确认删除' }).click();
    await expect(page).toHaveURL(/\/stocks$/);
    expect((await request.get('/api/stocks/demo_001')).status()).toBe(404);

    await page.getByRole('button', { name: '恢复原始数据' }).click();
    const restoring = page.getByRole('dialog', { name: '恢复原始数据' });
    await expect(restoring).toBeVisible();
    expect((await request.get('/api/stocks/demo_001')).status()).toBe(404);
    await restoring.getByRole('button', { name: '确认恢复' }).click();
    await expect(restoring).not.toBeVisible();
    await expect(page.getByText('Demo Starbridge', { exact: true })).toBeVisible();
  } finally {
    expect((await request.post('/api/system/reset-data')).ok()).toBe(true);
  }
});

test('移动端导航在菜单内循环焦点，关闭后返回入口', async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto('/');
  const open = page.getByRole('button', { name: '打开导航菜单' });
  await open.click();
  const drawer = page.getByRole('dialog', { name: '主导航菜单' });
  const close = drawer.getByRole('button', { name: '关闭导航菜单' });
  await expect(close).toBeFocused();
  await page.keyboard.press('Shift+Tab');
  await expect(drawer.getByRole('link', { name: '系统信息', exact: true })).toBeFocused();
  await page.keyboard.press('Tab');
  await expect(close).toBeFocused();
  await page.keyboard.press('Escape');
  await expect(drawer).toBeHidden();
  await expect(open).toBeFocused();

  await open.click();
  await drawer.getByRole('link', { name: '股票信息管理', exact: true }).click();
  await expect(drawer).toBeHidden();
  await expect(page.getByRole('main')).toBeFocused();
  await expect(page.getByRole('heading', { name: '股票信息管理', exact: true })).toBeVisible();
});
