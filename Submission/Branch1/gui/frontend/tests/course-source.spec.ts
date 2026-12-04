import { expect, test } from '@playwright/test';
import type { Page } from '@playwright/test';
import { readdir, readFile } from 'node:fs/promises';
import { relative, resolve } from 'node:path';
import { resolveSourceRange } from '../src/source-location';
import { traces } from '../src/visualization/traces';

const repository = resolve(import.meta.dirname, '../../..');
const entryPoints: Partial<Record<number, string>> = {
  15: 'src/cpu_main.cpp', 16: 'src/cpu_main.cpp', 21: 'src/main.cpp',
};

async function sourceDirectories() {
  const directories = (await readdir(resolve(repository, 'stages'), { withFileTypes: true }))
    .filter((entry) => entry.isDirectory() && /^\d{2}_/.test(entry.name))
    .map((entry) => `stages/${entry.name}`)
    .sort();
  directories.splice(14, 0, 'huawei-ascend/level15/source', 'huawei-ascend/level16/source');
  return directories;
}

function stageSource(page: Page, stage: number) {
  return page.locator('details').filter({ has: page.locator('summary').filter({ hasText: `第 ${stage} 关完整源码` }) });
}

test('每个演示步骤均可定位到原始源码', async () => {
  const courseDirectories = await sourceDirectories();
  expect(Object.keys(traces)).toHaveLength(courseDirectories.length);

  for (const [index, directory] of courseDirectories.entries()) {
    const stage = index + 1;
    const root = resolve(repository, directory);
    const entry = entryPoints[stage] ?? (await readdir(root)).find((file) => file.endsWith('.cpp'));
    const trace = traces[stage]?.();
    if (!entry || !trace) throw new Error(`第 ${stage} 关缺少源码入口或演示`);
    const files = new Map<string, string>();
    for (const [step, { title, source }] of trace.steps.entries()) {
      const path = source.path ?? entry;
      const text = files.get(path) ?? await readFile(resolve(root, path), 'utf8');
      files.set(path, text);
      expect.soft(resolveSourceRange(text, source), `第 ${stage} 关第 ${step + 1} 步「${title}」 ${path} — ${source.anchor}`).toBeDefined();
    }
  }
});

test('课程编号对应完整的原始源码文件', async ({ page }) => {
  const courseDirectories = await sourceDirectories();
  expect(courseDirectories).toHaveLength(21);

  await page.goto('./');
  await page.getByRole('link', { name: '关卡源码', exact: true }).click();
  const stages = page.getByRole('combobox', { name: '课程关卡' });
  const files = page.getByRole('combobox', { name: '源码文件' });
  const viewer = page.getByRole('region', { name: '完整源代码' });
  const code = viewer.locator('code');
  const lines = viewer.locator('[data-line]');
  await expect(stages.getByRole('option')).toHaveCount(21);

  for (const [index, directory] of courseDirectories.entries()) {
    const stage = index + 1;
    const root = resolve(repository, directory);
    const multiple = stage === 15 || stage === 16 || stage === 21;
    const originals = (await readdir(root, { withFileTypes: true, recursive: multiple }))
      .filter((entry) => entry.isFile())
      .map((entry) => relative(root, resolve(entry.parentPath, entry.name)))
      .filter((path) => !path.startsWith('tests/') && (path === 'CMakeLists.txt' || /\.(cpp|h|hpp|asc|sh)$/.test(path)));

    await stages.selectOption(String(stage));
    if (multiple) await expect(files.getByRole('option')).toHaveCount(originals.length);
    else expect(originals).toHaveLength(1);

    for (const path of originals) {
      if (multiple) await files.selectOption(path);
      const original = await readFile(resolve(root, path), 'utf8');
      await expect(code).toHaveJSProperty('textContent', original);
      await expect(code.locator('span').first()).toBeAttached();
      const count = original.split('\n').length - Number(original.endsWith('\n'));
      await expect(lines).toHaveCount(count);
      await expect(lines.last()).toHaveAttribute('data-line', String(count));
      await expect(page.getByRole('link', { name: '在 GitHub 查看' })).toHaveAttribute(
        'href', `https://github.com/Fantasy0504/------/blob/codex/sanitized-stock-analysis/${encodeURI(`${directory}/${path}`)}`,
      );
    }
  }
});

test('第 1～21 关在各自的功能页展开原始源码', async ({ page }) => {
  const courseDirectories = await sourceDirectories();
  const views = [
    { path: 'stocks?view=position', stages: [1] },
    { path: 'stocks/demo_001', stages: [2, 3] },
    { path: 'stocks/search-lab', stages: [4, 5, 6, 7, 8, 9, 10], chooseStage: true },
    { path: 'trading', stages: [11, 12, 13, 14], chooseStage: true },
    { path: 'parallel', stages: [15, 16], chooseStage: true },
    { path: 'knowledge-graph', stages: [17, 18, 19, 20], chooseStage: true },
    { path: 'ai', stages: [21] },
  ];

  await page.goto('./');
  for (const { path, stages, chooseStage } of views) {
    await page.goto(path);
    for (const stage of stages) {
      if (chooseStage) await page.getByRole('radio', { name: new RegExp(`^第 ${stage} 关 `) }).check();
      const disclosure = stageSource(page, stage);
      const summary = disclosure.locator('summary');
      const code = disclosure.getByRole('region', { name: '完整源代码' }).locator('code');
      const root = resolve(repository, courseDirectories[stage - 1]);
      const entry = entryPoints[stage] ?? (await readdir(root)).find((file) => file.endsWith('.cpp'));
      if (!entry) throw new Error(`第 ${stage} 关缺少入口文件`);

      await expect(summary).toBeVisible();
      await expect(disclosure).not.toHaveAttribute('open', '');
      const featureUrl = page.url();
      await summary.press('Enter');
      await expect(code).toHaveJSProperty('textContent', await readFile(resolve(root, entry), 'utf8'));
      await expect(code.locator('span').first()).toBeAttached();
      const firstLine = disclosure.locator('[data-line="1"]');
      expect(await firstLine.evaluate((line) => getComputedStyle(line, '::before').content)).toBe('"1"');
      await expect(page).toHaveURL(featureUrl);
      await summary.click();
      await expect(code).toBeHidden();
    }
  }
});

test('移动端在功能页切换和复制源码，总入口仍支持文件直达', async ({ context, page }) => {
  await context.grantPermissions(['clipboard-read', 'clipboard-write']);
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto('./');
  await page.goto('parallel?stage=16');
  const tradeId = page.getByRole('textbox', { name: '交易编号' });
  await tradeId.fill('6730372');
  const disclosure = stageSource(page, 16);
  const summary = disclosure.locator('summary');
  const files = disclosure.getByRole('combobox', { name: '源码文件' });
  const code = disclosure.getByRole('region', { name: '完整源代码' });
  const featureUrl = page.url();
  const npuFile = 'ascend/stock_vwap_npu.asc';

  await summary.click();
  await expect(files).toHaveValue('src/cpu_main.cpp');
  await files.selectOption(npuFile);
  await expect(code).toBeVisible();
  await summary.click();
  await expect(code).toBeHidden();
  await summary.click();
  await expect(files).toHaveValue(npuFile);
  await expect(page).toHaveURL(featureUrl);
  await expect(tradeId).toHaveValue('6730372');
  expect(await code.evaluate((element) => element.scrollWidth > element.clientWidth)).toBe(true);
  expect(await page.evaluate(() => document.documentElement.scrollWidth)).toBe(390);

  await disclosure.getByRole('button', { name: '复制代码' }).click();
  await expect(disclosure.getByRole('status').filter({ hasText: '已复制' })).toBeVisible();
  const original = await readFile(resolve(repository, 'huawei-ascend/level16/source', npuFile), 'utf8');
  expect(await page.evaluate(() => navigator.clipboard.readText())).toBe(original);

  const keyword = code.locator('code span').filter({ hasText: /^if$/ }).first();
  const lightColor = await keyword.evaluate((element) => getComputedStyle(element).color);
  expect(lightColor).not.toBe(await code.evaluate((element) => getComputedStyle(element).color));
  await page.getByRole('button', { name: '切换深色主题' }).click();
  const darkColor = await keyword.evaluate((element) => getComputedStyle(element).color);
  expect(darkColor).not.toBe(lightColor);
  expect(darkColor).not.toBe(await code.evaluate((element) => getComputedStyle(element).color));

  await page.goto(`source?stage=16&file=${encodeURIComponent(npuFile)}`);
  await expect(page.getByRole('combobox', { name: '源码文件' })).toHaveValue(npuFile);
  const sourceViewer = page.getByRole('region', { name: '完整源代码' });
  await expect(sourceViewer.locator('code')).toHaveJSProperty('textContent', original);
  await page.evaluate(() => navigator.clipboard.writeText(''));
  await sourceViewer.focus();
  await page.keyboard.press('ControlOrMeta+A');
  expect(await page.evaluate(() => window.getSelection()?.getRangeAt(0).toString())).toBe(original);
  await page.keyboard.press('ControlOrMeta+C');
  expect(await page.evaluate(() => navigator.clipboard.readText())).toBe(original);
  expect(await page.evaluate(async () => (await navigator.clipboard.read()).flatMap((item) => item.types))).toEqual(['text/plain']);
});
