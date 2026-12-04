import { cell, createTrace, row } from './model'
import type { Cell, Diagram, PlotNode, Row, Trace } from './model'

function characters(label: string, text: string, start = -1, end = -1): Row {
  return {
    label, compact: true,
    cells: Array.from(text, (value, index) => cell(value, undefined, index >= start && index < end ? 'current' : undefined)),
  }
}

function recognize(): Trace {
  const text = '在上交所上市、在A交所上市、在上交所上市。'
  const rule = '在***上市'
  const chars = Array.from(text)
  const matches: string[] = []
  const demo = createTrace(`用规则「${rule}」识别「${text}」`)
  function view(start?: number, end?: number) {
    const rows = [characters('待识别文本', text, start, end), characters('匹配规则', rule)]
    if (matches.length) rows.push({ label: '累计识别结果', cells: matches.map((match) => cell(match, undefined, 'result')) })
    return { kind: 'rows' as const, rows }
  }
  demo.add('拆分规则', '字面前缀是「在」，后缀是「上市」。中间连续三个星号各匹配一个汉字。', view(), { anchor: 'const auto prefix = rule.substr(0, firstStar);', lines: 2 })
  for (let i = 0; i < chars.length; i++) {
    if (chars[i] !== '在') continue
    const candidate = chars.slice(i + 1, i + 4).join('')
    const valid = /^\p{Unified_Ideograph}{3}$/u.test(candidate) && chars.slice(i + 4, i + 6).join('') === '上市'
    demo.add('BF 找到字面前缀', `从左向右搜索，在字符 ${i + 1} 找到「在」，核对其后的汉字和后缀。`, view(i, i + 6),
      { anchor: 'for (auto hit = FindLiteralBF(text, anchor, 0); hit != noMatch;', lines: 2 })
    if (valid) matches.push(candidate)
    demo.add(valid ? '识别到实体' : '候选未匹配', valid ? `「${candidate}」满足规则，追加到结果末尾。` : `「${candidate}」未满足三个连续汉字的条件，继续搜索。`, view(i + 1, i + 4),
      valid ? 'fout << text.substr(begin, end - begin) << \'\\n\';' : { anchor: 'end = HanRunEnd(text, begin, count);', lines: 3 })
  }
  demo.add('按文本顺序输出', '两次识别到「上交所」，各自保留为一条结果。', row('识别结果', matches.map((match, index) => cell(match, `第 ${index + 1} 条`, 'result'))),
    'fout << text.substr(begin, end - begin) << \'\\n\';')
  return demo
}

function positions(text: string, token: string) {
  const found: number[] = []
  for (let start = text.indexOf(token); start >= 0; start = text.indexOf(token, start + 1)) found.push(start)
  return found
}

function extract(): Trace {
  const first = '星桥科技'
  const second = '海州市'
  const text = `${first}位于${second}。${first}总部在${second}。`
  const codes = ['位于', '坐落于', '总部在']
  const matches: Cell[] = []
  const demo = createTrace(`抽取「${first}」与「${second}」在文本中的关系。`)
  const heads = positions(text, first)
  const tails = positions(text, second)
  const relation = '具有注册地址'
  demo.add('定位两个实体的所有出现位置', '分别用 BF 搜索两个完整实体，记录起点。下面的样例位置按字符计数。', {
    kind: 'rows', rows: [characters('待抽取文本', text),
      { label: first, cells: heads.map((start) => cell(`字符 ${start + 1}`, '实体 A', 'current')) },
      { label: second, cells: tails.map((start) => cell(`字符 ${start + 1}`, '实体 B', 'current')) }],
  }, { anchor: 'const auto firstPositions = FindAllPositions(source, first);', lines: 2 })
  demo.add('取出相应规则的中间文本', '关系规则要求 A 在 B 前，且两实体之间的文本和模板完全一致。', row(relation, codes.map((code) => cell(`A${code}B`))),
    '{"具有注册地址", {"A位于B", "A坐落于B", "A总部在B"}},')
  for (const start of heads) {
    const end = start + first.length
    for (const tail of tails.filter((offset) => offset >= end)) {
      const candidate = text.slice(end, tail)
      const found = codes.includes(candidate)
      if (found) matches.push(cell(`${first} → ${relation} → ${second}`, `规则 A${candidate}B`, 'result'))
      demo.add(found ? '匹配规则并输出三元组' : '跳过不匹配的实体组合', found
        ? `间隔文本「${candidate}」与规则一致，追加一条三元组。`
        : `间隔文本「${candidate}」未匹配完整规则。`, {
        kind: 'rows', rows: [characters('候选实体对及其间隔文本', text, start, tail + second.length),
          { label: '两实体之间', cells: [cell(candidate || '空', undefined, found ? 'current' : 'muted')] }],
      }, { anchor: 'if (rule.size() >= 2 && rule.front() == \'A\' && rule.back() == \'B\'', lines: found ? 3 : 2 })
    }
  }
  demo.add('返回关系结果', `两个不同位置都匹配到「${relation}」。原程序按匹配顺序保留两条三元组。`, row('三元组', matches),
    'fout << first << \'-\' << r[group].relation << \'-\' << second << \'\\n\';')
  return demo
}

const vertices: PlotNode[] = [
  { id: 'a', value: '星桥科技', note: '股票简称', x: 292, y: 116 },
  { id: 'b', value: '云帆电气', note: '股票简称', x: 545, y: 47 },
  { id: 'c', value: '滨江材料', note: '股票简称', x: 69, y: 199 },
  { id: 'industry', value: 'C40', note: '行业编码', x: 455, y: 142 },
  { id: 'city', value: '海州市', note: '城市', x: 163, y: 150 },
  { id: 'exchange', value: '上交所', note: '上市交易所', x: 288, y: 33 },
]

interface Triple {
  from: string
  to: string
  relation: string
  rank: number
}

const triples: Triple[] = [
  { from: 'a', to: 'industry', relation: '具有行业编码', rank: 2 },
  { from: 'a', to: 'city', relation: '位于城市', rank: 6 },
  { from: 'b', to: 'industry', relation: '具有行业编码', rank: 2 },
  { from: 'a', to: 'exchange', relation: '上市于', rank: 1 },
  { from: 'c', to: 'city', relation: '位于城市', rank: 6 },
]
const displayName = new Map(vertices.map(({ id, value }) => [id, value]))

function graphPlot(visible: Triple[], current: string[] = [], focus?: Triple): Diagram {
  return {
    kind: 'diagram', label: '知识图谱', width: 620, height: 234,
    nodes: vertices.map((vertex) => ({ ...vertex, mark: current.includes(vertex.id) ? 'current' : undefined })),
    edges: visible.map(({ from, to, relation }) => {
      const active = focus?.from === from && focus.to === to && focus.relation === relation
        || focus?.from === to && focus.to === from && focus.relation === relation
      return { from, to, label: active ? relation : undefined, mark: active ? 'current' : undefined }
    }),
  }
}

function adjacency(records: Triple[]) {
  const list = new Map<string, Triple[]>(vertices.map(({ id }) => [id, []]))
  for (const triple of records) {
    list.get(triple.from)!.unshift(triple)
    list.get(triple.to)!.unshift({ ...triple, from: triple.to, to: triple.from })
  }
  return list
}

function neighbors(): Trace {
  const source = 'a'
  const name = displayName.get(source)
  const demo = createTrace(`用 ${vertices.length} 个实体和 ${triples.length} 条关系建图，然后查找${name}的邻接记录。`)
  const graph: Triple[] = []
  demo.add('读取顶点表', '建立实体到顶点下标的对应关系。图中各顶点的邻接表初始为空。', graphPlot(graph),
    'vertices.push_back({entity, std::string(Trim(row.substr(0, split))), nullptr});')
  for (const triple of triples) {
    graph.push(triple)
    demo.add('把关系写成两条弧', `读取「${displayName.get(triple.from)} → ${triple.relation} → ${displayName.get(triple.to)}」，分别头插正反两条弧。`, graphPlot(graph, [triple.from, triple.to], triple),
      { anchor: 'addArc(triple.first, triple.second, triple.relationship);', lines: 2 })
  }
  const connected = adjacency(graph).get(source)!
  demo.add('从中心顶点沿弧链读取', `${name}的首条弧指向${displayName.get(connected[0].to)}，之后沿 nextarc 逐条访问。`, graphPlot(graph, [source]),
    'for (const auto* arc = vertex.firstarc; arc != nullptr; arc = arc->nextarc) {')
  for (const arc of connected) {
    demo.add('访问相邻实体', `读取 ${arc.relation} → ${displayName.get(arc.to)}，随后访问下一条弧。`, graphPlot(graph, [arc.from, arc.to], arc),
      { anchor: 'for (const auto* arc = vertex.firstarc; arc != nullptr; arc = arc->nextarc) {', lines: 3 })
  }
  demo.add('输出邻接表顺序', `${graph.length} 条原关系构成 ${graph.length * 2} 条双向弧。头插使同一顶点的后读入弧先被访问。`,
    row(`${name}的邻接记录`, connected.map((arc) => cell(displayName.get(arc.to)!, arc.relation, 'result'))),
    { anchor: 'fout << vertex.info << \' \' << arc->relationship << \' \'', lines: 2 })
  return demo
}

function recommend(): Trace {
  const source = 'industry'
  const list = adjacency(triples)
  const selected = new Set<string>()
  const demo = createTrace('以行业编码 C40 为依据，找出直接相邻的股票。')
  demo.add('定位依据实体', '使用完整名称 C40 找到对应的行业编码顶点，从其首条邻接弧开始。', graphPlot(triples, [source]), 'const int source = LocateVex(G, entityName);')
  for (const arc of list.get(source)!) {
    const vertex = vertices.find(({ id }) => id === arc.to)!
    if (vertex.note === '股票简称') {
      selected.add(vertex.id)
      demo.add('标记直接相连的股票', `遇到${vertex.value}，类型为股票简称，加入结果集合。`, graphPlot(triples, [source, ...selected], arc),
        { anchor: 'if (G.vertices[neighbor].entity == stockType) {', lines: 2 })
    }
  }
  const result = vertices.filter(({ id }) => selected.has(id))
  demo.add('按顶点表顺序整理结果', `${result.map(({ value }) => value).join('、')}具有直接依据。滨江材料只出现在其他邻接关系中。`, {
    kind: 'rows', rows: result.map((vertex) => ({ label: vertex.value,
      cells: [...list.get(vertex.id)!].sort((a, b) => b.rank - a.rank)
        .map((arc) => cell(displayName.get(arc.to)!, arc.relation, arc.to === source ? 'result' : undefined)),
    })),
  }, { anchor: 'constexpr int relationshipCount = 9;', lines: 11 })
  return demo
}

function answer(): Trace {
  const stock = 'a'
  const name = displayName.get(stock)
  const relation = '上市于'
  const question = `${name}在哪个交易所上市？`
  const demo = createTrace(`教学问答「${question}」使用内置图谱及模型输出样例。`)
  demo.add('读取问题', '原程序将问题提交给模型，取得结构化意图。演示预设这一步的模型输出。', row('提问', [cell(question)]),
    { path: 'src/qa.cpp', anchor: 'plan = askModel(client_, planningPrompt(), {{"question", question}}, debug, "语义分析",', lines: 2 })
  demo.add('核验结构化查询意图', '检查 attributes 意图、股票简称和关系字段。要求指定实体以正确类型出现在图谱中，并在问题里提及。',
    row('示例查询计划', [cell('attributes', '意图', 'current'), cell(name!, '股票简称'), cell(relation, '关系')]),
    { path: 'src/query.cpp', anchor: 'const auto id = graph.resolve(readString(name, MaxEntityBytes), type);', lines: 10 })
  const arc = adjacency(triples).get(stock)!.find((entry) => entry.relation === relation)!
  const evidenceId = `E${triples.findIndex((entry) => entry.from === arc.from && entry.to === arc.to && entry.relation === arc.relation) + 1}`
  const exchange = displayName.get(arc.to)
  demo.add('在邻接表中检索证据', `只读取${name}的「${relation}」关系，找到词条「${exchange}」。`, graphPlot(triples, [stock, arc.to], arc),
    { path: 'src/query.cpp', anchor: 'perRelation[static_cast<std::size_t>(arc->relationship)].try_emplace(arc->adjvex, arc->evidence);' })
  demo.add('准备答案模板和证据', `给三元组标注 ${evidenceId}，附上允许生成的句式。模型输出需要带该证据编号和完整占位符。`,
    row('输入给生成阶段', [cell(`${name} → ${relation} → ${exchange}`, evidenceId, 'current'), cell('{{stock}}在{{value}}上市。', '可用模板')]),
    { path: 'src/qa.cpp', anchor: 'const auto forms = triple.relationship == Relation::Exchange ? ExchangeForms : AttributeForms;', lines: 8 })
  demo.add('校验后填入证据内容', '原程序校验证据编号和句式，然后用图谱值填充占位符。生成失败时也可从同一证据组装保底答案。',
    row('经校验的样例回答', [cell(`${name}在${exchange}上市。 [${evidenceId}]`, undefined, 'result')]),
    { path: 'src/qa.cpp', anchor: 'for (const auto form : spec.forms) {', lines: 10 })
  return demo
}

export const graphTraces = { 17: recognize, 18: extract, 19: neighbors, 20: recommend, 21: answer }
