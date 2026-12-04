import type { SourceReference } from '../source-location'
import { bars, createTrace, treeDiagram } from './model'
import type { Mark, Trace, TreeNode, Volume } from './model'

const day = '10-22'
const daily = [
  { label: 'A', value: 48, city: '上海', industry: 'C40', day },
  { label: 'B', value: 21, city: '上海', industry: 'C40', day },
  { label: 'C', value: 53, city: '南京', industry: 'C40', day },
  { label: 'D', value: 31, city: '上海', industry: 'C40', day },
  { label: 'E', value: 21, city: '上海', industry: 'C40', day },
  { label: 'F', value: 65, city: '上海', industry: 'C40', day },
  { label: 'G', value: 39, city: '上海', industry: 'C32', day },
  { label: 'H', value: 30, city: '上海', industry: 'C40', day: '10-21' },
]
const maxDaily = Math.max(...daily.map(({ value }) => value))

function filteredSample(input: string, accept: (entry: (typeof daily)[number]) => boolean, source: SourceReference) {
  const demo = createTrace(input)
  const selected = daily.filter(accept)
  demo.add('筛选日行情', `按股票档案顺序读取指定条件的日记录。入选股票为 ${selected.map(({ label }) => label).join('、')}。`,
    bars('样例成交量（股）', daily, maxDaily, (i) => accept(daily[i]) ? 'current' : 'muted'),
    source)
  return { demo, selected }
}

function insertionSort(): Trace {
  const { demo, selected } = filteredSample('统计 10-22 的成交量，按升序排列。B 和 E 的成交量相同。', (entry) => entry.day === day,
    { anchor: 'if (record.detail[day].date == targetDate) {', lines: 2 })
  const order: (Volume | null)[] = [...selected]
  const view = (mark: (i: number) => Mark | undefined) => bars('顺序表中的成交量（股）', order, maxDaily, mark)
  demo.add('划定已排序区间', '位置 1 单独有序，从下一条记录开始向左寻找插入点。', view((i) => i === 0 ? 'result' : undefined), 'for (int i = 2; i <= SL.length; ++i) {')
  for (let end = 1; end < order.length; end++) {
    const pending = order[end]!
    order[end] = null
    demo.add('暂存待插入记录', `取出 ${pending.label}（${pending.value} 股），在位置 ${end + 1} 留出空位。`, view((i) => i === end ? 'current' : undefined),
      'const SortRecord pending = SL.elem[i];')
    let scan = end - 1
    while (scan >= 0) {
      const before = order[scan]!
      const shift = before.value > pending.value
      demo.add('从右向左比较', `${before.label} 的 ${before.value} 股${shift ? '大于' : '不大于'} ${pending.value} 股。${shift ? '将该记录右移。' : '在该记录后面插入。'}`,
        view((i) => i === scan ? 'current' : undefined),
        { anchor: 'if (volume >= SelectedVolume(SL.elem[j])) {', lines: shift ? 4 : 2 })
      if (!shift) break
      order[scan + 1] = before
      order[scan] = null
      scan--
    }
    order[scan + 1] = pending
    demo.add('填入插入位置', `把 ${pending.label} 放入位置 ${scan + 2}，前 ${end + 1} 项已按成交量升序排列。`,
      view((i) => i === scan + 1 ? 'current' : i <= end ? 'result' : undefined),
      'SL.elem[j + 1] = pending;')
  }
  demo.add('完成稳定排序', '成交量相同时，B 仍在 E 前面。', view(() => 'result'), 'InsertSort(SL, kcn, rmn);')
  return demo
}

function quickSort(): Trace {
  const { demo, selected } = filteredSample('筛选 10-22 的上海股票，按成交量升序排列。', (entry) => entry.day === day && entry.city === '上海',
    { anchor: 'if (record.city != targetCity) {', lines: 6 })
  const order: (Volume | null)[] = [...selected]
  const settled = new Set<number>()
  function view(left: number, right: number, current: number[]) {
    return bars('待分区的成交量（股）', order, maxDaily, (i) => {
      if (current.includes(i)) return 'current'
      if (settled.has(i)) return 'result'
      return i < left || i > right ? 'muted' : undefined
    })
  }

  function sort(first: number, last: number) {
    if (first >= last) return
    let left = first
    let right = last
    const pivot = order[first]!
    order[first] = null
    demo.add('取首项为基准', `处理区间 [${first + 1}, ${last + 1}]。暂存 ${pivot.label}（${pivot.value} 股），留下左侧空位。`, view(first, last, [left]),
      { anchor: 'SL.elem[0] = SL.elem[low];', lines: 3 })
    while (left < right) {
      while (left < right && order[right]!.value >= pivot.value) right--
      if (left < right) {
        const moved = order[right]!
        order[left] = moved
        order[right] = null
        demo.add('右侧小值填左坑', `右指针找到 ${moved.label}（${moved.value} 股），小于基准 ${pivot.value} 股，移入位置 ${left + 1}。`, view(first, last, [left, right]),
          'SL.elem[low] = SL.elem[high];')
      }
      while (left < right && order[left]!.value <= pivot.value) left++
      if (left < right) {
        const moved = order[left]!
        order[right] = moved
        order[left] = null
        demo.add('左侧大值填右坑', `左指针找到 ${moved.label}（${moved.value} 股），大于基准 ${pivot.value} 股，移入位置 ${right + 1}。`, view(first, last, [left, right]),
          'SL.elem[high] = SL.elem[low];')
      }
    }
    order[left] = pivot
    settled.add(left)
    demo.add('指针会合并写回基准', `把 ${pivot.label} 放回位置 ${left + 1}，接着只处理基准两侧的子区间。`, view(first, last, []), 'SL.elem[low] = SL.elem[0];')
    sort(first, left - 1)
    sort(left + 1, last)
  }

  sort(0, order.length - 1)
  demo.add('完成各子区间排序', '先递归处理左区间，再处理右区间。最终成交量升序排列。', bars('上海股票成交量（股）', order, maxDaily, () => 'result'),
    { anchor: 'const int pivot = Partition(SL, low, high, kcn, rmn);', lines: 3 })
  return demo
}

function heapSort(): Trace {
  const { demo, selected } = filteredSample('筛选 10-22 的 C40 行业股票，取成交量前三名。', (entry) => entry.day === day && entry.industry === 'C40',
    { anchor: 'if (record.briname != targetInd) {', lines: 6 })
  const heap: (Volume | null)[] = [...selected]
  const best: Volume[] = []

  function view(active: number[]) {
    function branch(index: number): TreeNode {
      const entry = heap[index]
      return {
        id: String(index), value: entry ? `${entry.label} · ${entry.value}` : '空位',
        mark: active.includes(index) ? 'current' : undefined,
        children: [2 * index + 1, 2 * index + 2].filter((child) => child < heap.length).map(branch),
      }
    }
    return treeDiagram('堆中的股票与成交量（股）', branch(0))
  }

  function adjust(start: number) {
    let root = start
    const pending = heap[root]!
    heap[root] = null
    demo.add('暂存待下沉项', `取出 ${pending.label}（${pending.value} 股），准备与子结点比较。`, view([root]), 'const HeapRecord pending = H.elem[s];')
    while (root * 2 + 1 < heap.length) {
      let child = root * 2 + 1
      if (child + 1 < heap.length && heap[child]!.value < heap[child + 1]!.value) child++
      const candidate = heap[child]!
      if (pending.value >= candidate.value) break
      heap[root] = candidate
      heap[child] = null
      demo.add('较大子结点上移', `${candidate.label} 的 ${candidate.value} 股大于 ${pending.value} 股，将它填入父位置，继续向下。`, view([root, child]),
        { anchor: 'H.elem[s] = H.elem[child];', lines: 3 })
      root = child
    }
    heap[root] = pending
    demo.add('完成一次下沉', `将 ${pending.label} 填回空位，这棵子树满足大顶堆条件。`, view([root]), 'H.elem[s] = pending;')
  }

  demo.add('顺序表视为完全二叉树', '从最后一个非叶结点向前调整，建立大顶堆。', view([]), { anchor: 'for (int s = H.length / 2; s >= 1; --s) {', lines: 2 })
  for (let index = Math.floor(heap.length / 2) - 1; index >= 0; index--) adjust(index)
  for (let rank = 1; rank <= 3 && heap.length; rank++) {
    const winner = heap[0]!
    best.push(winner)
    demo.add(`取出第 ${rank} 名`, `堆顶 ${winner.label} 有 ${winner.value} 股，是剩余记录中的最大值。`, view([0]), 'PrintHeapRecord(H.elem[1], output);')
    const tail = heap.pop()!
    if (heap.length) {
      heap[0] = tail
      demo.add('末项补到堆顶', `用 ${tail.label} 补到根，堆缩短为 ${heap.length} 项，再从根下沉。`, view([0]), { anchor: 'H.elem[1] = H.elem[H.length];', lines: 3 })
      adjust(0)
    }
  }
  demo.add('输出成交量前三名', best.map(({ label, value }, i) => `${i + 1}. ${label}（${value} 股）`).join('　'),
    bars('前三名（股，降序）', best, maxDaily, () => 'result'),
    { anchor: 'for (int emitted = 0; emitted < 3 && H.length > 0; ++emitted) {', lines: 2 })
  return demo
}

function mergeSort(): Trace {
  const records = [
    { label: 'A', entries: [{ label: '10-22', value: 20 }, { label: '10-20', value: 28 }, { label: '10-24', value: 18 }] },
    { label: 'B', entries: [{ label: '10-21', value: 32 }, { label: '10-22', value: 12 }, { label: '10-20', value: 19 }] },
  ]
  const demo = createTrace('把 C40 行业两支股票的日成交量按日期累加，再对每日总量进行稳定归并排序。')
  const totals = new Map<string, number>()
  const dailyMax = records.flatMap(({ entries }) => entries).reduce((sum, entry) => sum + entry.value, 0)
  function volumes() {
    return Array.from(totals, ([label, value]) => ({ label, value }))
  }
  demo.add('读取行业日行情', '按股票顺序遍历日记录，日期首次出现时分配顺序表位置。',
    bars('单股日成交量（股）', records.flatMap(({ label, entries }) => entries.map((entry) => ({ label: `${label} ${entry.label}`, value: entry.value }))), dailyMax, () => undefined),
    { anchor: 'if (record.briname != briname) {', lines: 5 })
  for (const stock of records) {
    for (const entry of stock.entries) {
      const total = (totals.get(entry.label) ?? 0) + entry.value
      totals.set(entry.label, total)
      const values = volumes()
      demo.add('归入同一日期', `加入 ${stock.label} 在 ${entry.label} 的 ${entry.value} 股，当日累计为 ${total} 股。`,
        bars('行业每日成交量（股）', values, dailyMax, (i) => values[i].label === entry.label ? 'current' : undefined),
        { anchor: 'const auto insertion = datePositions.emplace(detail.date, DL.length + 1);', lines: 9 })
    }
  }
  const order = volumes()
  const max = Math.max(...order.map(({ value }) => value))
  const view = (chosen: number[], start: number, end: number) => bars('待归并的每日成交量（股）', order, max,
    (i) => chosen.includes(i) ? 'current' : i < start || i > end ? 'muted' : undefined)

  function sort(start: number, end: number) {
    if (start >= end) return
    const mid = Math.floor((start + end) / 2)
    demo.add('把区间分为两半', `将 [${start + 1}, ${end + 1}] 在位置 ${mid + 1} 分开，先分别把左右两半排好。`, view([mid, mid + 1], start, end),
      { anchor: 'const int mid = left + (right - left) / 2;', lines: 3 })
    sort(start, mid)
    sort(mid + 1, end)
    let left = start
    let right = mid + 1
    const merged: Volume[] = []
    while (left <= mid && right <= end) {
      const a = order[left]
      const b = order[right]
      const takeLeft = a.value <= b.value
      const picked = takeLeft ? a : b
      merged.push(picked)
      demo.add('比较两侧首项并写入临时表', `${a.label} 有 ${a.value} 股，${b.label} 有 ${b.value} 股。先放入 ${picked.label}，等量时优先左边。`,
        view([left, right], start, end),
        { anchor: 'if (DL.elem[i].volume <= DL.elem[j].volume) {', lines: 5 })
      if (takeLeft) left++
      else right++
    }
    merged.push(...order.slice(left, mid + 1), ...order.slice(right, end + 1))
    order.splice(start, merged.length, ...merged)
    demo.add('补齐余项并写回', `将临时表中的 ${merged.map(({ label }) => label).join('、')} 依次写回 [${start + 1}, ${end + 1}]。`,
      view(order.map((_, i) => i).slice(start, end + 1), start, end),
      { anchor: 'while (i <= mid) {', lines: 11 })
  }

  sort(0, order.length - 1)
  demo.add('完成行业每日汇总', '按每日总成交量升序输出。等量的 10-22 和 10-21 保持首次出现的相对顺序。',
    bars('排序后的每日总量（股）', order, max, () => 'result'),
    'output << DL.elem[i].date << \' \' << DL.elem[i].volume << \'\\n\';')
  return demo
}

export const sortingTraces = { 11: insertionSort, 12: quickSort, 13: heapSort, 14: mergeSort }
