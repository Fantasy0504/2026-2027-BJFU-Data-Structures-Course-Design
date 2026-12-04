import { ArrowRight, Clock3, ListFilter, Play, Search } from 'lucide-react'
import { lazy, Suspense, useCallback, useEffect, useRef, useState } from 'react'
import type { FormEvent } from 'react'
import { ApiRequestError, errorMessage, formatCount, request, useRequest } from './api'
import type { GraphDirectory, GraphNeighbors, GraphRecommendations, GraphVertex, Metrics } from './api'
import { StageSource } from './course-source'
import { Link } from './navigation'
import type { Navigate, Theme } from './navigation'
import { Empty, Failure, Loading, PageTitle, Pagination, PanelTitle, Select, Status } from './ui'

const GraphChart = lazy(() => import('./graph-chart'))
const neighborPageSize = 10
const directoryPageSize = 5
const recommendationPageSize = 12
const defaultGraphEntity = '样例星桥'

export const graphAlgorithms = [
  { stage: 17, title: '实体识别', input: '规则与待识别文本' },
  { stage: 18, title: '关系抽取', input: '两个实体与待匹配文本' },
  { stage: 19, title: '图谱查询', input: '按实体查看邻接关系' },
  { stage: 20, title: '股票推荐', input: '按共同关系查找股票' },
] as const

export function graphRoute(stage: number, entity?: string) {
  const params = new URLSearchParams({ stage: String(stage) })
  if (entity !== undefined) params.set('entity', entity)
  return `/knowledge-graph?${params}`
}

type Run<T> =
  | { status: 'idle' | 'loading' }
  | { status: 'ready'; data: T; metrics: Metrics | null }
  | { status: 'error'; message: string; metrics: Metrics | null }

function useGraphRun<T>(path: string | null, body?: string) {
  const [attempt, setAttempt] = useState(0)
  const [state, setState] = useState<{ key: string; run: Run<T> }>()
  const key = `${attempt}:${path}:${body ?? ''}`

  useEffect(() => {
    if (path === null) return
    const controller = new AbortController()
    const options: RequestInit = { signal: controller.signal }
    if (body !== undefined) {
      options.method = 'POST'
      options.headers = { 'Content-Type': 'application/json' }
      options.body = body
    }
    request<T>(path, options).then(
      ({ data, metrics }) => {
        if (!controller.signal.aborted) setState({ key, run: { status: 'ready', data, metrics } })
      },
      (error: unknown) => {
        if (!controller.signal.aborted) {
          const metrics = error instanceof ApiRequestError ? error.metrics : null
          setState({ key, run: { status: 'error', message: errorMessage(error), metrics } })
        }
      },
    )
    return () => controller.abort()
  }, [key, path, body])

  const run: Run<T> = path === null ? { status: 'idle' } : state?.key === key ? state.run : { status: 'loading' }
  return { run, retry: () => setAttempt((value) => value + 1) }
}

function RunTime({ run }: { run: Run<unknown> }) {
  if (!('metrics' in run) || !run.metrics) return null
  return <span className="graph-runtime" title={`第 ${run.metrics.stage} 关 C++ 进程耗时`}><Clock3 size={16} aria-hidden="true" />运行 {formatCount(run.metrics.durationMs)} ms</span>
}

function GraphFeedback({ run, retry }: { run: Run<unknown>; retry: () => void }) {
  if (run.status === 'loading') return <Loading>正在运行课程程序…</Loading>
  if (run.status === 'error') return <Failure message={run.message} retry={retry} />
  return null
}

export function KnowledgeGraph({ stage, entity, go, theme }: { stage: string | null; entity: string | null; go: Navigate; theme: Theme }) {
  const algorithm = graphAlgorithms.find((candidate) => String(candidate.stage) === stage) ?? graphAlgorithms[2]
  return (
    <>
      <PageTitle title="股票知识图谱">
        查询合成图谱中的实体关系和股票推荐。
      </PageTitle>
      <section className="panel">
        <PanelTitle title="图谱实验" />
        <fieldset className="trading-algorithms">
          <legend className="sr-only">图谱实验</legend>
          {graphAlgorithms.map((candidate) => (
            <label className="trading-algorithm" key={candidate.stage}>
              <input type="radio" name="graph-algorithm" checked={candidate.stage === algorithm.stage}
                aria-label={`第 ${candidate.stage} 关 ${candidate.title}`} onChange={() => go(graphRoute(candidate.stage))} />
              <span><small>第 {candidate.stage} 关</small><strong>{candidate.title}</strong><span>{candidate.input}</span></span>
            </label>
          ))}
        </fieldset>
        <StageSource key={algorithm.stage} stage={algorithm.stage} />
      </section>
      {(algorithm.stage === 17 || algorithm.stage === 18) && <TextExperiment key={algorithm.stage} stage={algorithm.stage} go={go} />}
      {algorithm.stage === 19 && <Neighborhood key={entity} initialEntity={entity ?? defaultGraphEntity} theme={theme} />}
      {algorithm.stage === 20 && <Recommendations key={entity} initialEntity={entity ?? 'C40'} go={go} />}
    </>
  )
}

const recognitionSample = { rule: '在***上市', text: `${defaultGraphEntity}在上交所上市，某公司在深交所上市。` }
const extractionSample = { first: '甲公司', second: '武汉市', text: '甲公司位于武汉市。甲公司总部在武汉市。' }

interface ExtractedRelation {
  first: string
  relation: string
  second: string
}

interface TextResults {
  items: (string | ExtractedRelation)[]
  total: number
  nativeMessage: string | null
}

function TextExperiment({ stage, go }: { stage: 17 | 18; go: Navigate }) {
  const recognize = stage === 17
  const [rule, setRule] = useState(recognitionSample.rule)
  const [first, setFirst] = useState(extractionSample.first)
  const [second, setSecond] = useState(extractionSample.second)
  const [text, setText] = useState(recognize ? recognitionSample.text : extractionSample.text)
  const [body, setBody] = useState<string>()
  const { run, retry } = useGraphRun<TextResults>(body === undefined ? null : recognize ? '/api/graph/recognize' : '/api/graph/extract', body)
  const title = recognize ? '实体识别' : '关系抽取'

  function sample() {
    setRule(recognitionSample.rule)
    setFirst(extractionSample.first)
    setSecond(extractionSample.second)
    setText(recognize ? recognitionSample.text : extractionSample.text)
  }

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    setBody(JSON.stringify(recognize ? { rule, text } : { first, second, text }))
    retry()
  }

  return (
    <div className="graph-text-workspace">
      <section className="panel">
        <PanelTitle title={`${title}输入`}>
          {recognize ? '规则用一段连续星号表示要提取的汉字，每颗星对应一个汉字。' : '使用完整实体名称，原程序按内置规则匹配实体之间的关系。'}
        </PanelTitle>
        <form className="graph-form" onSubmit={submit}>
          {recognize ? (
            <label className="field"><span>识别规则</span><input value={rule} onChange={(event) => setRule(event.target.value)} spellCheck={false} /></label>
          ) : (
            <div className="graph-paired-fields">
              <label className="field"><span>实体 A</span><input value={first} onChange={(event) => setFirst(event.target.value)} /></label>
              <label className="field"><span>实体 B</span><input value={second} onChange={(event) => setSecond(event.target.value)} /></label>
            </div>
          )}
          <div className="field">
            <label htmlFor="graph-match-text">待匹配文本</label>
            <textarea id="graph-match-text" rows={4} value={text} aria-describedby="graph-line-hint" onChange={(event) => setText(event.target.value)} />
          </div>
          <p id="graph-line-hint" className="graph-note">按一行提交，可保留空格与标点。</p>
          <div className="actions">
            <button className="button button-primary" disabled={run.status === 'loading'} type="submit"><Play size={15} aria-hidden="true" />运行{title}</button>
            <button className="button" type="button" onClick={sample}>填入示例</button>
          </div>
        </form>
      </section>
      <section className="panel">
        <PanelTitle title={`${title}结果`} actions={<RunTime run={run} />} />
        {run.status === 'idle' && <Empty>提交输入后，原程序的结果会按输出顺序显示。</Empty>}
        <GraphFeedback run={run} retry={retry} />
        {run.status === 'ready' && (
          run.data.items.length === 0 ? <Empty>{run.data.nativeMessage}</Empty> : (
            <>
              <p className="graph-result-note" role="status">共 {formatCount(run.data.total)} 条，按原程序顺序列出。</p>
              <div className="table-scroll">
                <table className="graph-table" aria-label={`${title}结果`}>
                  <thead>{recognize
                    ? <tr><th scope="col">序号</th><th scope="col">匹配实体</th></tr>
                    : <tr><th scope="col">序号</th><th scope="col">实体 A</th><th scope="col">关系</th><th scope="col">实体 B</th></tr>}</thead>
                  <tbody>{run.data.items.map((item, index) => (
                    <tr key={index}>
                      <td>{index + 1}</td>
                      {typeof item === 'string'
                        ? <td><Link className="graph-link" to={graphRoute(19, item)} go={go}>{item}</Link></td>
                        : <><td>{item.first}</td><td>{item.relation}</td><td>{item.second}</td></>}
                    </tr>
                  ))}</tbody>
                </table>
              </div>
            </>
          )
        )}
      </section>
    </div>
  )
}

type EntitySelection = { entity: string } | { id: number }

function Neighborhood({ initialEntity, theme }: { initialEntity: string; theme: Theme }) {
  const [draft, setDraft] = useState(initialEntity)
  const [directoryQuery, setDirectoryQuery] = useState({ q: '', page: 1 })
  const [directoryAttempt, setDirectoryAttempt] = useState(0)
  const [selection, setSelection] = useState<EntitySelection>({ entity: initialEntity })
  const [relation, setRelation] = useState('')
  const [page, setPage] = useState(1)
  const chartPanel = useRef<HTMLElement>(null)
  const directoryParams = new URLSearchParams({ q: directoryQuery.q, page: String(directoryQuery.page), pageSize: String(directoryPageSize) })
  const directory = useRequest<GraphDirectory>(`/api/graph/entities?${directoryParams}`, directoryAttempt)
  const params = new URLSearchParams({ page: String(page), pageSize: String(neighborPageSize) })
  if ('id' in selection) params.set('id', String(selection.id))
  else params.set('entity', selection.entity)
  if (relation !== '') params.set('relation', relation)
  const { run, retry } = useGraphRun<GraphNeighbors>(`/api/graph/neighbors?${params}`)
  const result = run.status === 'ready' ? run.data : null
  const center = result?.center

  const select = useCallback((vertex: GraphVertex, focusChart = false) => {
    setDraft(vertex.name)
    setSelection({ id: vertex.id })
    setPage(1)
    setRelation('')
    if (focusChart) chartPanel.current?.focus({ preventScroll: true })
  }, [])

  const selectFromGraph = useCallback((vertex: GraphVertex) => {
    select(vertex, true)
  }, [select])

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    setDirectoryQuery({ q: draft, page: 1 })
    setSelection({ entity: draft })
    setPage(1)
    setRelation('')
    retry()
  }

  return (
    <div className="graph-explorer">
      <section className="panel graph-directory">
        <PanelTitle title="实体目录" />
        <form className="graph-form" onSubmit={submit}>
          <label className="field"><span>实体名称</span><input value={draft} onChange={(event) => setDraft(event.target.value)} placeholder={`如 ${defaultGraphEntity}、上交所`} /></label>
          <p className="graph-note">输入完整名称查询，或从匹配列表选择实体。</p>
          <button className="button button-primary" type="submit"><Search size={16} aria-hidden="true" />查找实体</button>
        </form>
        <div className="graph-directory-heading">
          <h3>{directoryQuery.q ? '匹配实体' : '浏览实体'}</h3>
          {directoryQuery.q && <button type="button" className="button button-small" onClick={() => setDirectoryQuery({ q: '', page: 1 })}>全部</button>}
        </div>
        {directory.loading && <Loading>正在读取实体目录…</Loading>}
        {directory.error && <Failure message={directory.error} retry={() => setDirectoryAttempt((value) => value + 1)} />}
        {directory.data && (directory.data.items.length ? (
          <>
            <ul className="graph-entity-list" aria-label="可选实体">
              {directory.data.items.map((vertex) => (
                <li key={vertex.id}>
                  <button type="button" aria-current={center?.id === vertex.id ? 'true' : undefined}
                    onClick={() => select(vertex)}>
                    <span><strong>{vertex.name}</strong><small>{vertex.type} · #{vertex.id}</small></span><ArrowRight size={16} aria-hidden="true" />
                  </button>
                </li>
              ))}
            </ul>
            <Pagination page={directory.data.page} size={directory.data.pageSize} total={directory.data.total}
              change={(next) => setDirectoryQuery({ q: directoryQuery.q, page: next })} label="实体目录分页" />
          </>
        ) : <Empty>没有匹配的实体。</Empty>)}
      </section>

      <div className="graph-view">
        <section className="panel graph-neighborhood" ref={chartPanel} tabIndex={-1} aria-label="邻接关系图">
          <PanelTitle title="邻接关系图" actions={<RunTime run={run} />} />
          <div className="graph-view-toolbar">
            <div className="graph-center" aria-live="polite">
              {center && <><strong>{center.name}</strong><Status>{center.type}</Status></>}
            </div>
            <div className="graph-filter">
              <ListFilter size={17} aria-hidden="true" />
              <label htmlFor="graph-relation-filter">关系类型</label>
              <Select id="graph-relation-filter" value={relation} disabled={run.status === 'loading'}
                onChange={(event) => { setRelation(event.target.value); setPage(1) }}>
                <option value="">全部关系</option>
                {directory.data?.relations.map(({ id, name }) => <option key={id} value={id}>{name}</option>)}
              </Select>
            </div>
          </div>
          <GraphFeedback run={run} retry={retry} />
          {result && !center && <Empty>没有找到该名称的实体。可从左侧目录选择实体。</Empty>}
          {result && center && (result.items.length > 0 ? (
            <Suspense fallback={<Loading>正在绘制邻接关系图…</Loading>}>
              <GraphChart center={center} arcs={result.items} select={selectFromGraph} theme={theme} />
            </Suspense>
          ) : <Empty>{relation ? '该实体没有此类型的邻接关系。' : '该实体在原始图谱中没有邻接关系。'}</Empty>)}
          {result && (
            <dl className="graph-catalog-stats" aria-label="课程图谱规模">
              <div><dt>实体</dt><dd>{formatCount(result.vertexCount)}</dd></div>
              <div><dt>双向弧</dt><dd>{formatCount(result.directedArcCount)}</dd></div>
              <div><dt>当前关系</dt><dd>{formatCount(result.total)}</dd></div>
            </dl>
          )}
        </section>

        {result && center && result.items.length > 0 && (
          <section className="panel">
            <PanelTitle title="关系明细">按原邻接表顺序列出。选择相邻实体可查看它的图谱。</PanelTitle>
            <div className="table-scroll">
              <table className="graph-table" aria-label="关系明细">
                <thead><tr><th scope="col">关系</th><th scope="col">相邻实体</th><th scope="col">实体类型</th></tr></thead>
                <tbody>{result.items.map(({ to, relation: edge }, index) => (
                  <tr key={index}>
                    <td>{edge.name}</td>
                    <td><button type="button" className="graph-link" onClick={() => selectFromGraph(to)}>{to.name}</button></td>
                    <td>{to.type}</td>
                  </tr>
                ))}</tbody>
              </table>
            </div>
            {result.total > result.pageSize && <Pagination page={result.page} size={result.pageSize} total={result.total} change={setPage} label="关系分页" />}
          </section>
        )}
      </div>
    </div>
  )
}

function Recommendations({ initialEntity, go }: { initialEntity: string; go: Navigate }) {
  const [draft, setDraft] = useState(initialEntity)
  const [entity, setEntity] = useState(initialEntity)
  const [page, setPage] = useState(1)
  const params = new URLSearchParams({ entity, page: String(page), pageSize: String(recommendationPageSize) })
  const { run, retry } = useGraphRun<GraphRecommendations>(`/api/graph/recommendations?${params}`)
  const result = run.status === 'ready' ? run.data : null

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    setEntity(draft)
    setPage(1)
    retry()
  }

  return (
    <>
      <section className="panel">
        <PanelTitle title="按实体推荐">输入完整实体名称，例如行业编码 C40 或城市 上海市。</PanelTitle>
        <form className="graph-form graph-recommend-form" onSubmit={submit}>
          <label className="field"><span>推荐依据实体</span><input value={draft} onChange={(event) => setDraft(event.target.value)} /></label>
          <button className="button button-primary" type="submit" disabled={run.status === 'loading'}><Search size={16} aria-hidden="true" />运行推荐</button>
        </form>
      </section>
      <section className="panel">
        <PanelTitle title="推荐结果" actions={<RunTime run={run} />} />
        <GraphFeedback run={run} retry={retry} />
        {result && !result.entity && <Empty>原始图谱中没有找到该实体。</Empty>}
        {result?.entity && (
          <>
            <p className="graph-recommend-summary" role="status">
              <Link className="graph-link" go={go} to={graphRoute(19, result.entity.name)}>{result.entity.name}</Link>
              <Status>{result.entity.type}</Status>
              <span>共 {formatCount(result.total)} 只股票</span>
            </p>
            {result.items.length === 0 ? <Empty>该实体没有直接相邻的股票。</Empty> : (
              <ol className="graph-recommendations" aria-label="推荐股票">
                {result.items.map(({ stock, evidence, attributes }) => (
                  <li key={stock.id}>
                    <article className="graph-stock-card">
                      <header>
                        <h3>{stock.name}</h3>
                        <Link className="button button-small" go={go} to={graphRoute(19, stock.name)} label={`查看${stock.name}邻接图`}>查看图谱 <ArrowRight size={14} aria-hidden="true" /></Link>
                      </header>
                      <div className="graph-evidence">
                        <p>推荐依据</p>
                        <ul>
                          {evidence.map(({ from, to, relation }, index) => (
                            <li key={index}>{from.name} <span aria-hidden="true">→</span> {relation.name} <span aria-hidden="true">→</span> {to.name}</li>
                          ))}
                        </ul>
                      </div>
                      <details>
                        <summary>查看股票属性（{attributes.length}）</summary>
                        <dl>{attributes.map(({ relation, to }, index) => <div key={index}><dt>{relation.name}</dt><dd>{to.name}</dd></div>)}</dl>
                      </details>
                    </article>
                  </li>
                ))}
              </ol>
            )}
            {result.total > result.pageSize && <Pagination page={result.page} size={result.pageSize} total={result.total} change={setPage} label="推荐分页" />}
          </>
        )}
      </section>
    </>
  )
}
