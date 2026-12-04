import { cell, createTrace, row, treeDiagram } from './model'
import type { Mark, Trace, TreeNode } from './model'

const archive = [
  { key: 'Delta', name: '星桥科技' }, { key: 'Beacon', name: '北辰材料' },
  { key: 'Forge', name: '云帆电气' }, { key: 'Aurora', name: '晨光电机' },
  { key: 'Cedar', name: '青松光学' }, { key: 'Elm', name: '榆林电子' }, { key: 'Grove', name: '林海设备' },
]
const directory = archive.slice(0, 4).map(({ name }) => name)
const keys = ['D', 'B', 'F', 'A', 'C', 'E', 'G']

function sequence(values: string[], mark: (index: number) => Mark | undefined) {
  return row('顺序表（下标从 1 开始）', values.map((value, index) => cell(value, `位置 ${index + 1}`, mark(index))))
}

function storage(): Trace {
  const demo = createTrace(`按文件顺序读取 ${directory.join('、')}，查询位置 2。`)
  demo.add('读取档案', '每读完一条记录，就把股票基本信息和对应日行情装入顺序表。', row('文件中的记录顺序', directory.map((name) => cell(name))), 'ReadFile(L, "stocks.txt", "detail");')
  for (const [index, name] of directory.entries()) {
    demo.add('追加记录', `将${name}写入 elem[${index + 1}]，表长更新为 ${index + 1}。elem[0] 是保留槽。`,
      sequence(directory.slice(0, index + 1), (i) => i === index ? 'current' : undefined),
      { anchor: 'stock& next = L.elem[L.length + 1];', lines: 4 })
  }
  demo.add('按位置读取', `位置 2 在合法范围内，直接读取 elem[2]，返回${directory[1]}及其日行情。`, sequence(directory, (i) => i === 1 ? 'result' : undefined),
    'const stock& s = L.elem[pos];')
  return demo
}

function deleteRecord(): Trace {
  const target = directory[1]
  const demo = createTrace(`从 ${directory.length} 条档案中删除简称为「${target}」的第一条记录。`)
  const values = [...directory]
  demo.add('载入顺序表', '从位置 1 开始按股票简称定位记录。', sequence(values, () => undefined), 'ReadFile(L, "stocks.txt", "detail");')
  const index = values.indexOf(target)
  for (let i = 0; i < index; i++) {
    demo.add('比较股票简称', `${values[i]}与目标简称不同，继续检查下一个位置。`, sequence(values, (j) => j === i ? 'current' : undefined),
      { anchor: 'while (pos <= L.length && L.elem[pos].indusname != indusname) {', lines: 2 })
  }
  demo.add('命中并保留删除副本', `在位置 ${index + 1} 找到${target}。原程序先独立复制这条记录及日行情。`, sequence(values, (i) => i === index ? 'current' : undefined),
    'auto deleted = make_unique<stock>(target);')
  for (let i = index; i < values.length - 1; i++) {
    values[i] = values[i + 1]
    values[i + 1] = '空位'
    demo.add('后续记录前移', `把${values[i]}从位置 ${i + 2} 移到位置 ${i + 1}。`, sequence(values, (j) => j === i ? 'current' : undefined),
      'L.elem[i] = std::move(L.elem[i + 1]);')
  }
  values.pop()
  demo.add('缩短表长', `表长从 ${directory.length} 减为 ${values.length}，剩余记录的相对顺序保持一致。`, sequence(values, () => 'result'), '--L.length;')
  return demo
}

function modifyRecord(): Trace {
  const target = directory[2]
  const oldName = `${target}有限公司`
  const newName = `${target}股份有限公司`
  const demo = createTrace(`将「${target}」的公司全称改为「${newName}」。`)
  demo.add('载入顺序表', '顺序读入原档案，按简称找到第一条匹配记录。', sequence(directory, () => undefined), 'ReadFile(L, "stocks.txt", "detail");')
  for (let i = 0; i <= 2; i++) {
    const found = directory[i] === target
    demo.add('检查当前位置', found ? `位置 ${i + 1} 的简称匹配，取得要修改的记录。` : `${directory[i]}的简称不匹配，继续查找。`, sequence(directory, (j) => j === i ? 'current' : undefined),
      { anchor: 'if (s.indusname != indusname) {', lines: 3 })
  }
  demo.add('更新全称字段', `写入「${newName}」，返回更新后的档案。可继续通过同一个简称定位该记录。`, row('位置 3 的公司全称', [cell(oldName, '原值', 'muted'), cell(newName, '更新结果', 'result')]),
    's.wholecompany.swap(newcompany);')
  return demo
}

function sequentialSearch(): Trace {
  const target = 'Forge'
  const values = archive.map(({ key }) => key)
  const demo = createTrace(`在原始顺序表中精确查找英文名「${target}」。`)
  demo.add('从表首开始', '保持文件中的原顺序，依次比较每条记录的英文名。', sequence(values, () => undefined), 'for (int pos = 1; pos <= L.length; ++pos) {')
  for (const [index, key] of values.entries()) {
    const found = key === target
    demo.add(found ? '命中目标' : '比较英文名', found ? `第 ${index + 1} 次比较命中，返回位置 ${index + 1}。` : `${key} 与 ${target} 不同，比较下一条。`,
      sequence(values, (i) => i === index ? (found ? 'result' : 'current') : i < index ? 'muted' : undefined),
      { anchor: 'if (L.elem[pos].sname == sname) {', lines: found ? 2 : 1 })
    if (found) break
  }
  return demo
}

function binarySearch(): Trace {
  const target = 'Elm'
  const values = archive.map(({ key }) => key)
  const demo = createTrace(`先按英文名排序，再精确查找「${target}」。`)
  demo.add('读取原始顺序', '折半前，原程序先用冒泡排序把英文名排成升序。', sequence(values, () => undefined), 'BubbleSort(L);')
  for (let end = values.length - 1; end > 0; end--) {
    let swapped = false
    for (let i = 0; i < end; i++) {
      if (values[i] > values[i + 1]) {
        const previous = values[i]
        values[i] = values[i + 1]
        values[i + 1] = previous
        swapped = true
      }
    }
    if (!swapped) break
    demo.add('冒泡排序', `完成一趟相邻比较，把当前区间最大键 ${values[end]} 放到位置 ${end + 1}。`, sequence(values, (i) => i === end ? 'current' : i > end ? 'result' : undefined),
      'std::swap(L.elem[pos], L.elem[pos + 1]);')
  }
  let low = 0
  let high = values.length - 1
  while (low <= high) {
    const mid = Math.floor((low + high) / 2)
    const key = values[mid]
    const found = key === target
    const choice = key < target ? '目标更大，保留右半区。' : '目标更小，保留左半区。'
    demo.add(found ? '命中中间位置' : '计算并比较中点', `区间 [${low + 1}, ${high + 1}]，中点为 ${mid + 1}（${key}）。${found ? `返回位置 ${mid + 1}。` : choice}`,
      sequence(values, (i) => i === mid ? (found ? 'result' : 'current') : i < low || i > high ? 'muted' : undefined),
      { anchor: 'const int mid = low + (high - low) / 2;', lines: found ? 4 : 10 })
    if (found) break
    if (key < target) low = mid + 1
    else high = mid - 1
  }
  return demo
}

interface BinaryNode {
  key: string
  left?: BinaryNode
  right?: BinaryNode
}

function bstSearch(): Trace {
  const target = 'E'
  const root: BinaryNode = { key: keys[0] }
  const demo = createTrace(`按 ${keys.join('、')} 的顺序插入英文键，再查找 ${target}。`)
  function scene(active: string, mark: Mark = 'current') {
    function branch(node: BinaryNode): TreeNode {
      return {
        id: node.key, value: node.key, mark: node.key === active ? mark : undefined,
        children: [node.left, node.right].flatMap((child) => child ? [branch(child)] : []),
      }
    }
    return treeDiagram('二叉排序树', branch(root))
  }
  demo.add('建立根结点', `第一条记录 ${root.key} 成为根。小键向左，大键向右。`, scene(root.key),
    { anchor: 'BSTNode** link = &T;', lines: 11 })
  for (const key of keys.slice(1)) {
    let node = root
    let direction: 'left' | 'right' = key < node.key ? 'left' : 'right'
    let child = node[direction]
    while (child) {
      node = child
      direction = key < node.key ? 'left' : 'right'
      child = node[direction]
    }
    node[direction] = { key }
    demo.add('插入叶子结点', `${key} 沿比较路径抵达空指针，挂到 ${node.key} 的${direction === 'left' ? '左' : '右'}边。`, scene(key),
      '*link = new BSTNode{std::move(e), nullptr, nullptr};')
  }
  let current: BinaryNode | undefined = root
  while (current) {
    if (current.key === target) {
      demo.add('命中目标结点', `找到英文键 ${target}，返回该结点中的股票记录。`, scene(current.key, 'result'),
        { anchor: 'const int order = sname.compare(node->data.sname);', lines: 3 })
      break
    }
    const left: boolean = target < current.key
    demo.add('沿有序指针下降', `${target} ${left ? '<' : '>'} ${current.key}，进入${left ? '左' : '右'}子树。`, scene(current.key),
      'node = order < 0 ? node->lchild : node->rchild;')
    current = left ? current.left : current.right
  }
  return demo
}

interface BNode {
  id: string
  keys: string[]
  children: BNode[]
}

function btreeSearch(): Trace {
  const target = 'E'
  const demo = createTrace(`依次插入 ${keys.join('、')}，构建三阶 B 树并查找 ${target}。`)
  let id = 0
  function node(values: string[], children: BNode[] = []): BNode {
    return { id: String(id++), keys: values, children }
  }
  let root = node([])
  function scene(active: BNode, mark: Mark = 'current') {
    function branch(value: BNode): TreeNode {
      return {
        id: value.id, value: value.keys.join(' · ') || '空结点',
        note: value.keys.length === 3 ? '溢出' : undefined, mark: value === active ? mark : undefined,
        children: value.children.map(branch),
      }
    }
    return treeDiagram('三阶 B 树', branch(root))
  }
  function position(value: BNode, key: string) {
    const index = value.keys.findIndex((existing) => key <= existing)
    return index === -1 ? value.keys.length : index
  }
  function insert(value: BNode, key: string): { key: string; right: BNode } | undefined {
    const index = position(value, key)
    if (value.children.length) {
      const promotion = insert(value.children[index], key)
      if (!promotion) return
      value.keys.splice(index, 0, promotion.key)
      value.children.splice(index + 1, 0, promotion.right)
      demo.add('中间键上提', `把 ${promotion.key} 提到父结点，原子结点分为左右两部分。`, scene(value), { anchor: 'SplitBTreeNode(node, rightChild, key, rec);', lines: 3 })
    } else {
      value.keys.splice(index, 0, key)
      demo.add('在叶结点插入', `按关键字顺序放入 ${key}。三阶 B 树的结点最多容纳两个键。`, scene(value), { anchor: 'node->K[pos] = std::move(key);', lines: 2 })
    }
    if (value.keys.length < 3) return
    const [middle, rightKey] = value.keys.splice(1)
    return { key: middle, right: node([rightKey], value.children.splice(2)) }
  }

  demo.add('初始化三阶 B 树', '从空树开始，结点插入第三个键时需要分裂。', scene(root), 'BTree T = nullptr;')
  for (const key of keys) {
    const promotion = insert(root, key)
    if (promotion) {
      root = node([promotion.key], [root, promotion.right])
      demo.add('根分裂并增高', `以中间键 ${promotion.key} 建立新根，两边保留较小和较大的键。`, scene(root), { anchor: 'BTNode* root = spares[nextSpare].release();', lines: 7 })
    }
  }
  let current: BNode | undefined = root
  while (current) {
    const index = position(current, target)
    if (current.keys[index] === target) {
      demo.add('命中结点内的键', `在结点 [${current.keys.join(', ')}] 中找到 ${target}，返回关联记录。`, scene(current, 'result'), 'return {T, pos, 1};')
      break
    }
    demo.add('选择子结点区间', `依次比较结点 [${current.keys.join(', ')}] 中的键，${target} 落在第 ${index + 1} 个子区间。`, scene(current), 'T = T->ptr[pos - 1];')
    current = current.children[index]
  }
  return demo
}

interface TrieNode {
  prefix: string
  word?: string
  children: Map<string, TrieNode>
}

function trieSearch(): Trace {
  const words = ['AB', 'ABA', 'AC', 'BA']
  const prefix = 'AB'
  const root: TrieNode = { prefix: '', children: new Map() }
  const demo = createTrace(`写入 ${words.join('、')}，查找前缀「${prefix}」。`)
  function orderedChildren(node: TrieNode) {
    return Array.from(node.children.values()).sort((a, b) => a.prefix < b.prefix ? -1 : 1)
  }
  function scene(active: string, matches: string[] = []) {
    function branch(node: TrieNode): TreeNode {
      const mark = matches.includes(node.prefix) ? 'result' : node.prefix === active ? 'current' : undefined
      return {
        id: node.prefix, value: node.prefix.at(-1) ?? '根', note: node.word, mark,
        children: orderedChildren(node).map(branch),
      }
    }
    return treeDiagram('ASCII 字典树', branch(root))
  }
  demo.add('建立空根', '每条边对应英文名中的一个 ASCII 字符。共享前缀的记录复用结点。', scene(''),
    'std::unique_ptr<TNode, decltype(&ReleaseTrieNodes)> root(new TNode{}, &ReleaseTrieNodes);')
  for (const word of words) {
    let cursor = root
    for (const letter of word) {
      if (!cursor.children.has(letter)) {
        cursor.children.set(letter, { prefix: cursor.prefix + letter, children: new Map() })
      }
      cursor = cursor.children.get(letter)!
    }
    cursor.word = word
    demo.add('标记完整英文名', `逐字符写入 ${word}，并在末结点保存股票记录。`, scene(word), 'node->herbPtr = &record;')
  }
  let start = root
  for (const letter of prefix) {
    start = start.children.get(letter)!
    demo.add('跟随前缀边', `沿 ${letter} 边走到前缀 ${start.prefix}。`, scene(start.prefix), 'root = root->child[index];')
  }
  const matches: string[] = []
  function collect(node: TrieNode) {
    if (node.word) {
      matches.push(node.word)
      demo.add('收集终止结点', `收下 ${node.word}，再按 ASCII 顺序访问子结点。`, scene(node.prefix, matches), 'matches.push_back(node->herbPtr);')
    }
    orderedChildren(node).forEach(collect)
  }
  collect(start)
  demo.add('返回匹配记录', `输出顺序为 ${matches.join('、')}。`, row(`前缀 ${prefix}`, matches.map((word) => cell(word, undefined, 'result'))),
    { anchor: 'for (const stock* record : matches) {', lines: 2 })
  return demo
}

const hashKeys = ['Apex', 'Bpex', 'Cpex']

function hash(key: string): number {
  return new TextEncoder().encode(key).reduce((address, byte, index) => {
    const position = index % 397
    return (address + byte * position * position) % 397
  }, 0)
}

function openAddressing(): Trace {
  const target = hashKeys[2]
  const start = hash(target)
  const capacity = 400
  const slots: (string | undefined)[] = Array(capacity)
  const shown = [0, 1, 2, 3].map((index) => (start + index) % capacity)
  const demo = createTrace(`以 ${hashKeys.join('、')} 制造同址冲突，精确查找 ${target}。`)
  function scene(active = -1, mark: Mark = 'current') {
    return row('散列表局部（400 槽）', shown.map((slot) => cell(slots[slot] ?? '空槽', `槽 ${slot}`, slot === active ? mark : undefined)))
  }
  demo.add('计算初始地址', `累加每个字节乘位置平方并对 397 取余。三个键仅第 0 位不同，初始地址均为 ${start}。`, scene(start), 'address = (address + code * index * index) % modulus;')
  for (const key of hashKeys) {
    let slot = hash(key)
    while (slots[slot]) {
      demo.add('冲突后线性探测', `${key} 遇到 ${slots[slot]}，以 (槽号 + 1) mod 400 继续。`, scene(slot), 'slot = (slot + 1) % m;')
      slot = (slot + 1) % capacity
    }
    slots[slot] = key
    demo.add('写入空槽', `把 ${key} 放入第一个可用的槽 ${slot}。`, scene(slot), 'HT.key[result.slot] = std::move(s);')
  }
  let slot = start
  let probes = 1
  while (slots[slot] !== target) {
    demo.add('重新走探测序列', `第 ${probes} 次比较遇到 ${slots[slot]}，继续检查相邻槽。`, scene(slot), 'slot = (slot + 1) % m;')
    slot = (slot + 1) % capacity
    probes++
  }
  demo.add('命中记录', `第 ${probes} 次探测在槽 ${slot} 找到 ${target}。`, scene(slot, 'result'), 'return {slot, probes, true};')
  return demo
}

function chainedHash(): Trace {
  const target = hashKeys[2]
  const bucket = hash(target)
  const chain: string[] = []
  const demo = createTrace(`把 ${hashKeys.join('、')} 写入同一散列桶，并查找 ${target}。`)
  function scene(active?: string, mark: Mark = 'current') {
    return { kind: 'rows' as const, rows: [{ label: `桶 ${bucket} 的链表`, linked: true,
      cells: [cell('头结点', '哨兵'), ...chain.map((key) => cell(key, undefined, key === active ? mark : undefined)), cell('空指针', '链尾', 'muted')],
    }] }
  }
  demo.add('定位桶和哨兵', `相同散列地址 ${bucket} 共用一个带头结点的单链表。`, scene(), { anchor: 'LNode* head = H == nullptr ? nullptr : H[Hash(s.sname)];', lines: 7 })
  for (const key of hashKeys) {
    chain.push(key)
    demo.add('向桶内链表尾插', `把 ${key} 接在当前链尾，保留同桶记录的原始顺序。`, scene(key), '*link = new LNode{std::move(s), nullptr};')
  }
  for (const [index, key] of chain.entries()) {
    const found = key === target
    demo.add(found ? '链内命中' : '沿 next 指针查找', `从哨兵下一项开始，比较第 ${index + 1} 个结点 ${key}。${found ? `返回桶 ${bucket} 中的记录。` : '继续跟随 next。'}`,
      scene(key, found ? 'result' : 'current'),
      found ? 'return &node->data;' : 'if (node->data.sname == key) {')
    if (found) break
  }
  return demo
}

export const searchTraces = {
  1: storage, 2: deleteRecord, 3: modifyRecord, 4: sequentialSearch, 5: binarySearch,
  6: bstSearch, 7: btreeSearch, 8: trieSearch, 9: openAddressing, 10: chainedHash,
}
