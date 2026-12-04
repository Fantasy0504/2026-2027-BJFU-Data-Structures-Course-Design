import { cell, createTrace, row, treeDiagram } from './model'
import type { Mark, Trace, TreeNode } from './model'

interface Trade {
  id: string
  stock: string
  date: string
  price: number
  volume: number
}

const trades: Trade[] = [
  { id: 'T01', stock: 'A', date: '10-22', price: 10, volume: 10 },
  { id: 'T02', stock: 'B', date: '10-22', price: 11, volume: 8 },
  { id: 'T03', stock: 'A', date: '10-22', price: 12, volume: 30 },
  { id: 'T04', stock: 'A', date: '10-21', price: 8, volume: 4 },
  { id: 'T05', stock: 'A', date: '10-22', price: 11, volume: 20 },
]

interface Total {
  volume: number
  turnover: number
}

const zero: Total = { volume: 0, turnover: 0 }

function add(a: Total, b: Total): Total {
  return { volume: a.volume + b.volume, turnover: a.turnover + b.turnover }
}

function amounts(trade: Trade): Total {
  return { volume: trade.volume, turnover: trade.price * trade.volume }
}

function sameDay(trade: Trade, target: Trade) {
  return trade.stock === target.stock && trade.date === target.date
}

function tradeRow(label: string, values: Trade[], mark: (trade: Trade) => Mark | undefined) {
  return row(label, values.map((trade) => cell(`${trade.id} · ${trade.stock}`, `${trade.date} · ${trade.volume} 股 × $${trade.price}`, mark(trade))))
}

function vwapResult(target: Trade, total: Total) {
  const vwap = total.turnover / total.volume
  const success = target.price > vwap
  return {
    description: `VWAP = $${total.turnover} ÷ ${total.volume} 股 = $${vwap.toFixed(4)}/股。目标成交价 $${target.price}${success ? '高于' : '未高于'} VWAP，按卖方规则判定为${success ? '投资成功' : '投资失败'}。`,
    scene: row('目标成交前缀', [cell(`${total.volume} 股`, '累计量'), cell(`$${total.turnover}`, '累计成交额'), cell(`$${vwap.toFixed(4)}`, '每股 VWAP', 'result'),
      cell(success ? '投资成功' : '投资失败', `${target.id} · $${target.price}`)]),
  }
}

function sequentialVwap(): Trace {
  const targetIndex = 4
  const target = trades[targetIndex]
  const demo = createTrace('评价交易 T05，取同股同日的成交前缀，用 2 个核分段累加。')
  demo.add('按编号定位目标', `在原始文件第 ${targetIndex + 1} 行找到 ${target.id}，只扫描截至该行的记录。`,
    tradeRow('原始成交顺序', trades, (trade) => trade === target ? 'current' : undefined),
    { path: 'src/trade_utils.cpp', anchor: 'int position = LocateTrade_Sq(all, tradeId);  // 返回从 1 开始的逻辑位序', lines: 3 })
  const prefix = trades.slice(0, targetIndex + 1).filter((trade) => sameDay(trade, target))
  demo.add('筛选同股同日', `保留 ${prefix.map(({ id }) => id).join('、')}，保持原始文件顺序。`,
    tradeRow('用于计算的前缀', trades, (trade) => prefix.includes(trade) ? 'result' : 'muted'),
    { path: 'src/trade_utils.cpp', anchor: 'if (all.elem[i].stockcode == target.stockcode &&', lines: 4 })

  const cores = 2
  const base = Math.floor(prefix.length / cores)
  const extra = prefix.length % cores
  const groups = Array.from({ length: cores }, (_, core) => {
    const start = core * base + Math.min(core, extra)
    return prefix.slice(start, start + base + Number(core < extra))
  })
  demo.add('划分连续区间', `平均每核 ${base} 笔，余数 ${extra} 笔按核号从小到大各分一笔。`, {
    kind: 'rows', rows: groups.map((group, core) => ({ label: `AIV ${core}`, cells: group.map((trade) => cell(trade.id, `${trade.volume} 股 / $${amounts(trade).turnover}`, 'current')) })),
  }, { path: 'ascend/stock_vwap_npu.asc', anchor: 'uint32_t base = n / cores;', lines: 14 })
  const partials = groups.map((group) => group.map(amounts).reduce(add, zero))
  demo.add('计算每个分区的和', '每个核独立累计两列数值，得到局部成交量和成交额。',
    row('局部和', partials.map((sum, core) => cell(`${sum.volume} 股 / $${sum.turnover}`, `AIV ${core}`, 'result'))),
    { path: 'ascend/stock_vwap_npu.asc', anchor: 'for (uint32_t i = begin; i < end; ++i) {', lines: 4 })
  const sum = partials.reduce(add, zero)
  demo.add('归约局部和', '分别相加所有分区的成交量和成交额，得到目标前缀总量。', row('归约结果', [cell(`${sum.volume} 股`, '总成交量', 'current'), cell(`$${sum.turnover}`, '总成交额', 'current')]),
    { path: 'ascend/stock_vwap_npu.asc', anchor: 'for (uint32_t core = 0; core < cores; ++core) {', lines: 4 })
  const { description, scene } = vwapResult(target, sum)
  demo.add('计算 VWAP 并比较', description, scene,
    { path: 'src/trade_utils.cpp', anchor: 'const long long vwapFloor = sum.turnover / sum.volume;', lines: 4 })
  return demo
}

function treeVwap(): Trace {
  const target = trades[2]
  const allDay = trades.filter((trade) => sameDay(trade, target))
  const position = allDay.indexOf(target)
  const leaves = 2 ** Math.ceil(Math.log2(allDay.length))
  const subtree: (Total | undefined)[] = Array(2 * leaves)
  const prefix: (Total | undefined)[] = Array(2 * leaves)
  const demo = createTrace('评价交易 T03。将同一股票的整日成交装入二叉树，取目标叶子的前缀和。')

  function view(label: string, values: (Total | undefined)[], current: number[], mark: Mark = 'current') {
    function branch(index: number): TreeNode {
      const value = values[index]
      const leaf = index >= leaves
      const trade = allDay[index - leaves]
      return {
        id: String(index), value: value ? `${value.volume} 股` : '待计算',
        note: value ? `$${value.turnover}${leaf ? ` · ${trade?.id ?? '补零'}` : ''}` : undefined,
        mark: current.includes(index) ? mark : undefined,
        children: leaf ? [] : [branch(2 * index), branch(2 * index + 1)],
      }
    }
    return treeDiagram(label, branch(1))
  }

  demo.add('筛选同股整日记录', `整日保留 ${allDay.map(({ id }) => id).join('、')}。目标 ${target.id} 位于保留列表的第 ${position + 1} 项。`,
    tradeRow('原始成交顺序', trades, (trade) => allDay.includes(trade) ? 'result' : 'muted'),
    { path: 'src/trade_utils.cpp', anchor: 'if (all[i].stockcode != all[found].stockcode || all[i].date != all[found].date)', lines: 9 })
  for (let i = 0; i < leaves; i++) subtree[leaves + i] = i < allDay.length ? amounts(allDay[i]) : zero
  demo.add('叶结点不足时补零', `把 ${allDay.length} 笔成交补齐到 ${leaves} 片叶子，新增叶结点的两项数值置零。`,
    view('子树和 B', subtree, Array.from({ length: leaves }, (_, i) => leaves + i)),
    { path: 'src/bi_tree.cpp', anchor: 'void ResetTreeValues(const vector<trades> &A, int leaves)', lines: 14 })

  for (let width = leaves / 2; width >= 1; width /= 2) {
    const filled: number[] = []
    for (let index = width; index < 2 * width; index++) {
      subtree[index] = add(subtree[2 * index]!, subtree[2 * index + 1]!)
      filled.push(index)
    }
    demo.add('自下而上计算子树和', `从左右子结点各取成交量与成交额，在本层 ${width} 个结点分别求和。`, view('子树和 B', subtree, filled),
      { path: 'src/bi_tree.cpp', anchor: 'StoreVolume(B[current], sumVolumeB[current], sumVolumeB[left] + sumVolumeB[right]);', lines: 2 })
  }

  for (let width = 1; width <= leaves; width *= 2) {
    const filled: number[] = []
    for (let offset = 0; offset < width; offset++) {
      const index = width + offset
      const parent = Math.floor(index / 2)
      if (offset === 0) prefix[index] = subtree[index]
      else if (offset % 2 === 1) prefix[index] = prefix[parent]
      else prefix[index] = add(prefix[parent - 1]!, subtree[index]!)
      filled.push(index)
    }
    const detail = width === 1 ? '根的前缀和等于整棵树的子树和。' : '最左结点取自己的 B 值，右孩子继承双亲的 C 值，其余左孩子把上一棵子树的 C 加上自己的 B 值。'
    demo.add('自上而下计算前缀和', detail, view('前缀和 C', prefix, filled), { path: 'src/bi_tree.cpp', anchor: 'if (j == 1) {', lines: width === 1 ? 4 : 18 })
  }

  const index = leaves + position
  demo.add('读取目标叶子', `取出 ${target.id} 对应叶子的前缀和。后续同日成交保留在树中，只进入自己的前缀。`, view('前缀和 C', prefix, [index], 'result'),
    { path: 'src/cpu_main.cpp', anchor: 'int position = leaves - 1 + targetPosition;', lines: 2 })
  const { description, scene } = vwapResult(target, prefix[index]!)
  demo.add('计算 VWAP 并比较', description, scene,
    { path: 'src/trade_utils.cpp', anchor: 'const long long vwapFloor = sum.turnover_t / sum.volume_t;', lines: 4 })
  return demo
}

export const parallelTraces = { 15: sequentialVwap, 16: treeVwap }
