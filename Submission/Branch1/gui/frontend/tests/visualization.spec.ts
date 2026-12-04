import { expect, test } from '@playwright/test';
import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';

test('算法可视化的 21 关可以逐步查看并得到对应的教学结果', async ({ page }) => {
  const outcomes = [
    ['按位置读取', '北辰材料'],
    ['缩短表长', '晨光电机'],
    ['更新全称字段', '云帆电气股份有限公司'],
    ['命中目标', 'Forge'],
    ['命中中间位置', 'Elm'],
    ['命中目标结点', 'E'],
    ['命中结点内的键', 'E'],
    ['返回匹配记录', 'ABA'],
    ['命中记录', 'Cpex'],
    ['链内命中', 'Cpex'],
    ['完成稳定排序', '65'],
    ['完成各子区间排序', '39'],
    ['输出成交量前三名', '53'],
    ['完成行业每日汇总', '10-24'],
    ['计算 VWAP 并比较', '$11.3333'],
    ['计算 VWAP 并比较', '$11.5000'],
    ['按文本顺序输出', '上交所'],
    ['返回关系结果', '星桥科技 → 具有注册地址 → 海州市'],
    ['输出邻接表顺序', '上交所'],
    ['按顶点表顺序整理结果', '云帆电气'],
    ['校验后填入证据内容', '星桥科技在上交所上市。 [E4]'],
  ];
  await page.goto('./');
  await page.getByRole('navigation', { name: '主导航' }).getByRole('link', { name: '算法可视化' }).click();
  await expect(page.getByRole('heading', { name: '算法可视化', exact: true })).toBeVisible();
  const lab = page.getByRole('region', { name: '算法演示' });
  const stages = lab.getByRole('combobox', { name: '课程关卡' });
  const progress = lab.getByRole('slider', { name: '步骤进度' });
  const scene = lab.locator('.visualization-scene');
  const activeLine = lab.getByRole('region', { name: '完整源代码' }).locator('[data-highlighted]').first();
  await expect(stages.getByRole('option')).toHaveCount(outcomes.length);

  for (const [index, [heading, result]] of outcomes.entries()) {
    await stages.selectOption(String(index + 1));
    await expect(progress).toHaveValue('1');
    await expect(activeLine).toBeAttached();
    await expect(lab.getByRole('button', { name: '上一步' })).toBeDisabled();
    await lab.getByRole('button', { name: '下一步' }).click();
    await expect(progress).toHaveValue('2');
    await expect(activeLine).toBeAttached();
    await progress.press('End');
    await expect(lab.getByRole('heading', { name: heading, exact: true })).toBeVisible();
    await expect(activeLine).toBeAttached();
    await expect(scene).toContainText(result);
    await expect(lab.getByRole('button', { name: '下一步' })).toBeDisabled();

    if (index === 12) await expect(scene.locator('li strong')).toHaveText(['65', '53', '48']);
    if (index === 13) await expect(scene.locator('li small')).toHaveText(['10-24', '10-22', '10-21', '10-20']);
    if (index === 17) await expect(scene.getByRole('listitem')).toHaveCount(2);
    if (index === 18) await expect(scene.locator('li strong')).toHaveText(['上交所', '海州市', 'C40']);
  }
});

test('播放与单步切换跟随并行源码，手动浏览后仍可定位并复制全文', async ({ context, page }) => {
  await context.grantPermissions(['clipboard-read', 'clipboard-write']);
  const root = resolve(import.meta.dirname, '../../../huawei-ascend/level15/source');
  const cpuPath = 'src/trade_utils.cpp';
  const npuPath = 'ascend/stock_vwap_npu.asc';
  const [cpu, npu] = await Promise.all([readFile(resolve(root, cpuPath), 'utf8'), readFile(resolve(root, npuPath), 'utf8')]);

  await page.goto('visualization?stage=15');
  const lab = page.getByRole('region', { name: '算法演示' });
  const progress = lab.getByRole('slider', { name: '步骤进度' });
  const source = lab.getByRole('region', { name: '完整源码', exact: true });
  const files = source.getByRole('combobox', { name: '源码文件' });
  const viewer = source.getByRole('region', { name: '完整源代码' });
  const marked = viewer.locator('[data-highlighted]');

  async function expectPosition(path: string, original: string, snippet: string, count: number) {
    const line = original.split('\n').findIndex((value) => value.includes(snippet)) + 1;
    expect(line).toBeGreaterThan(0);
    await expect(files).toHaveValue(path);
    await expect(viewer.locator('code')).toHaveJSProperty('textContent', original);
    await expect(marked).toHaveCount(count);
    await expect(marked.first()).toHaveAttribute('data-line', String(line));
    await expect(marked.last()).toHaveAttribute('data-line', String(line + count - 1));
    await expect.poll(() => viewer.evaluate((pane) => {
      const active = pane.querySelector('.source-active-range')?.getBoundingClientRect();
      const marker = pane.querySelector('[data-highlighted]')?.getBoundingClientRect();
      const bounds = pane.getBoundingClientRect();
      return !!active && !!marker && Math.abs(active.top - marker.top) < 1 && active.top >= bounds.top - 1
        && active.bottom <= bounds.bottom + 1 && pane.scrollTop > 0;
    })).toBe(true);
  }

  await expectPosition(cpuPath, cpu, 'int position = LocateTrade_Sq(all, tradeId);', 3);
  await lab.getByRole('button', { name: '下一步' }).click();
  await expectPosition(cpuPath, cpu, 'if (all.elem[i].stockcode == target.stockcode &&', 4);

  await page.clock.install();
  await lab.getByRole('button', { name: '播放', exact: true }).click();
  await page.clock.runFor(850);
  await expect(progress).toHaveValue('3');
  await lab.getByRole('button', { name: '暂停', exact: true }).click();
  await expectPosition(npuPath, npu, 'uint32_t base = n / cores;', 14);

  await files.selectOption('CMakeLists.txt');
  await expect(viewer.locator('code')).toHaveJSProperty('textContent', await readFile(resolve(root, 'CMakeLists.txt'), 'utf8'));
  await expect(marked).toHaveCount(0);
  await source.getByRole('button', { name: '定位当前步骤' }).click();
  await expectPosition(npuPath, npu, 'uint32_t base = n / cores;', 14);

  await lab.getByRole('button', { name: '上一步' }).click();
  await expectPosition(cpuPath, cpu, 'if (all.elem[i].stockcode == target.stockcode &&', 4);
  await progress.press('End');
  await expectPosition(cpuPath, cpu, 'const long long vwapFloor = sum.turnover / sum.volume;', 4);

  await source.getByRole('button', { name: '复制代码' }).click();
  await expect(source.getByRole('status')).toHaveText('已复制');
  expect(await page.evaluate(() => navigator.clipboard.readText())).toBe(cpu);
  await page.evaluate(() => navigator.clipboard.writeText(''));
  await viewer.focus();
  await page.keyboard.press('ControlOrMeta+A');
  expect(await page.evaluate(() => window.getSelection()?.getRangeAt(0).toString())).toBe(cpu);
  await page.keyboard.press('ControlOrMeta+C');
  expect(await page.evaluate(() => navigator.clipboard.readText())).toBe(cpu);
  expect(await page.evaluate(async () => (await navigator.clipboard.read()).flatMap((item) => item.types))).toEqual(['text/plain']);
});

test('移动端可播放、暂停和回退 B 树分裂，并打开对应源码', async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto('./');
  await page.getByRole('link', { name: '查看第 7 关可视化' }).click();
  await expect(page).toHaveURL(/\/visualization\?stage=7$/);
  const lab = page.getByRole('region', { name: '算法演示' });
  const progress = lab.getByRole('slider', { name: '步骤进度' });
  const viewer = lab.getByRole('region', { name: '完整源代码' });
  await expect(progress).toHaveValue('1');

  await page.clock.install();
  await lab.getByRole('button', { name: '播放', exact: true }).click();
  await page.clock.runFor(850);
  await expect(progress).toHaveValue('2');
  await lab.getByRole('button', { name: '暂停', exact: true }).click();
  await page.clock.runFor(900);
  await expect(progress).toHaveValue('2');
  await lab.getByRole('button', { name: '下一步' }).click();
  await lab.getByRole('button', { name: '下一步' }).click();
  const diagram = lab.getByRole('region', { name: '三阶 B 树' });
  await expect(diagram).toContainText('B · D · F');
  await expect(diagram).toContainText('溢出');
  await lab.getByRole('button', { name: '下一步' }).click();
  await expect(lab.getByRole('heading', { name: '根分裂并增高' })).toBeVisible();
  await expect(diagram.locator('.visualization-node')).toHaveCount(3);
  await expect(viewer.locator('[data-highlighted]')).toHaveCount(7);
  expect(await viewer.evaluate((pane) => pane.scrollTop)).toBeGreaterThan(0);
  expect(await page.evaluate(() => document.documentElement.scrollWidth)).toBe(390);
  await lab.getByRole('button', { name: '上一步' }).click();
  await expect(diagram).toContainText('溢出');
  await lab.getByRole('button', { name: '从头开始' }).click();
  await expect(progress).toHaveValue('1');

  await lab.getByRole('link', { name: '查看对应源码' }).click();
  await expect(page).toHaveURL(/\/source\?stage=7$/);
  await expect(page.getByRole('heading', { name: '关卡源码', exact: true })).toBeVisible();
  await expect(page.getByRole('combobox', { name: '课程关卡' })).toHaveValue('7');
  await page.getByRole('link', { name: '查看算法可视化' }).click();
  await expect(progress).toHaveValue('1');
});
