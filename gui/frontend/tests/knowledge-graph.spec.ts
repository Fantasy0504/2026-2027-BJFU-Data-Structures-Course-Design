import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { expect, test } from '@playwright/test';
import type { Page } from '@playwright/test';

import { screenshots } from './screenshots';

function nextRun(page: Page, operation: string) {
  return page.waitForResponse(response => new URL(response.url()).pathname === `/api/graph/${operation}`);
}

test('第 17 关保留重复、汉字通配和未匹配结果', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  await page.goto('/knowledge-graph?stage=17');
  await page.getByLabel('识别规则', { exact: true }).fill('在***上市');
  await page.getByLabel('待匹配文本', { exact: true }).fill('先在上交所上市，再在深交所上市。后来又在上交所上市。');
  const response = nextRun(page, 'recognize');
  await page.getByRole('button', { name: '运行实体识别' }).click();
  const envelope = await (await response).json();
  expect(envelope.data.items).toEqual(['上交所', '深交所', '上交所']);
  expect(envelope.metrics).toMatchObject({ stage: 17, exitCode: 0 });
  const table = page.getByRole('table', { name: '实体识别结果' });
  await expect(table.getByRole('link')).toHaveText(['上交所', '深交所', '上交所']);
  await expect(page.getByText(`运行 ${envelope.metrics.durationMs} ms`, { exact: true })).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '16-graph-recognition.png'), fullPage: true });

  await page.getByLabel('待匹配文本', { exact: true }).fill('没有上市地点');
  await page.getByRole('button', { name: '运行实体识别' }).click();
  await expect(page.getByText('无匹配', { exact: true })).toBeVisible();
  await page.getByLabel('待匹配文本', { exact: true }).fill('一行\n两行');
  await page.getByRole('button', { name: '运行实体识别' }).click();
  await expect(page.getByRole('alert')).toContainText('需要填写一行文本');
});

test('第 18 关展示原生三元组并保留实体内部空格和连字符', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  await page.goto('/knowledge-graph?stage=17');
  await page.getByRole('radio', { name: '第 18 关 关系抽取' }).check();
  await expect(page).toHaveURL(/stage=18$/);
  await page.getByLabel('实体 A', { exact: true }).fill('A-股');
  await page.getByLabel('实体 B', { exact: true }).fill('North-Desk 机构');
  await page.getByLabel('待匹配文本', { exact: true }).fill('A-股隶属North-Desk 机构。A-股所属机构为North-Desk 机构。');
  const response = nextRun(page, 'extract');
  await page.getByRole('button', { name: '运行关系抽取' }).click();
  const envelope = await (await response).json();
  const triple = { first: 'A-股', second: 'North-Desk 机构', relation: '所属机构' };
  expect(envelope.data.items).toEqual([triple, triple]);
  expect(envelope.metrics.stage).toBe(18);
  const table = page.getByRole('table', { name: '关系抽取结果' });
  await expect(table.getByRole('row', { name: /A-股 所属机构 North-Desk 机构/ })).toHaveCount(2);
  await page.screenshot({ path: resolve(screenshots, '17-graph-extraction.png'), fullPage: true });

  await page.getByLabel('待匹配文本', { exact: true }).fill('A-股的公告。');
  await page.getByRole('button', { name: '运行关系抽取' }).click();
  await expect(page.getByText('实体之间不存在关系', { exact: true })).toBeVisible();
});

test('第 19 关在生产页面绘制合成图谱，支持筛选和展开', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const errors: string[] = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.goto('/');
  await page.getByRole('link', { name: '打开图谱查询', exact: true }).click();
  await expect(page).toHaveURL(/\/knowledge-graph\?stage=19$/);
  const graph = page.getByRole('region', { name: '邻接关系图' });
  const canvas = graph.locator('canvas').first();
  await expect(graph.getByText('样例星桥', { exact: true })).toBeVisible();
  await expect(graph.getByText('71', { exact: true })).toBeVisible();
  await expect(graph.getByText('216', { exact: true })).toBeVisible();
  await expect(canvas).toBeVisible();
  await expect.poll(() => canvas.evaluate((node: HTMLCanvasElement) => {
    const image = node.getContext('2d')?.getImageData(0, 0, node.width, node.height).data;
    if (!image) return 0;
    let count = 0;
    for (let index = 3; index < image.length; index += 4) if (image[index] > 150) count++;
    return count;
  })).toBeGreaterThan(500);
  const table = page.getByRole('table', { name: '关系明细' });
  await expect(table.getByRole('row')).toHaveCount(10);
  await page.screenshot({ path: resolve(screenshots, '14-graph-neighbors.png'), fullPage: true });

  await page.getByLabel('关系类型', { exact: true }).selectOption({ label: '上市于' });
  await expect(table.getByRole('row')).toHaveCount(2);
  await expect(table.getByRole('button', { name: '上交所', exact: true })).toBeVisible();
  const destination = await canvas.evaluate((node: HTMLCanvasElement) => {
    // The filtered attribute is the hollow node on the right side of the chart.
    const background = getComputedStyle(node).getPropertyValue('--background').trim();
    const [red, green, blue] = [1, 3, 5].map(offset => parseInt(background.slice(offset, offset + 2), 16));
    const start = Math.floor(node.width / 2);
    const width = node.width - start;
    const pixels = node.getContext('2d')!.getImageData(start, 0, width, node.height).data;
    const bounds = node.getBoundingClientRect();
    let x = 0, y = 0, count = 0;
    for (let cursor = 0; cursor < pixels.length; cursor += 4) {
      if (pixels[cursor] === red && pixels[cursor + 1] === green && pixels[cursor + 2] === blue && pixels[cursor + 3] === 255) {
        const pixel = cursor / 4;
        x += start + pixel % width;
        y += Math.floor(pixel / width);
        count++;
      }
    }
    return count ? { x: bounds.x + x / count * bounds.width / node.width, y: bounds.y + y / count * bounds.height / node.height } : null;
  });
  expect(destination).not.toBeNull();
  await page.mouse.click(destination!.x, destination!.y);
  await expect(graph.getByText('上交所', { exact: true })).toBeVisible();
  const rowButton = table.getByRole('button').first();
  const nextEntity = await rowButton.textContent();
  await rowButton.focus();
  await page.keyboard.press('Enter');
  await expect(graph.getByText(nextEntity!, { exact: true })).toBeVisible();

  await page.getByLabel('实体名称', { exact: true }).fill('制造业');
  await page.getByRole('button', { name: '查找实体' }).click();
  await expect(graph.getByText('行业大类', { exact: true })).toBeVisible();
  await page.getByRole('button', { name: '切换深色主题' }).click();
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto('/knowledge-graph?stage=19');
  await expect(graph.locator('canvas').first()).toBeVisible();
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth)).toBe(true);
  expect(errors).toEqual([]);
});

test('第 20 关展示三只 C40 股票的直接依据，可查看属性和图谱', async ({ page }) => {
  await mkdir(screenshots, { recursive: true });
  const response = nextRun(page, 'recommendations');
  await page.goto('/knowledge-graph?stage=20');
  const envelope = await (await response).json();
  expect(envelope.metrics.stage).toBe(20);
  expect(envelope.metrics.durationMs).toBeGreaterThanOrEqual(0);
  const list = page.getByRole('list', { name: '推荐股票', exact: true });
  await expect(list.getByRole('heading', { level: 3 })).toHaveText(['样例星桥', '样例青帆', '样例云汀']);
  await expect(page.getByText('共 3 只股票', { exact: true })).toBeVisible();
  const first = list.getByRole('article').first();
  await expect(first.getByText(/样例星桥.*具有行业编码.*C40/)).toBeVisible();
  await page.screenshot({ path: resolve(screenshots, '15-graph-recommendations.png'), fullPage: true });
  await first.getByText('查看股票属性（9）', { exact: true }).click();
  await expect(first.getByText('所属机构', { exact: true })).toBeVisible();
  await first.getByRole('link', { name: '查看样例星桥邻接图' }).click();
  await expect(page.getByRole('region', { name: '邻接关系图' }).getByText('样例星桥', { exact: true })).toBeVisible();

  await page.getByRole('radio', { name: '第 20 关 股票推荐' }).check();
  await page.getByLabel('推荐依据实体', { exact: true }).fill('未收录的机构');
  await page.getByRole('button', { name: '运行推荐' }).click();
  await expect(page.getByText('原始图谱中没有找到该实体。', { exact: true })).toBeVisible();
});
