import { Clock3, Search } from 'lucide-react'
import { useEffect, useId, useRef, useState } from 'react'
import type { FormEvent } from 'react'
import { ApiRequestError, errorMessage, formatCount, formatNumber, request } from './api'
import type { Metrics, Stock } from './api'
import { StageSource } from './course-source'
import { Link } from './navigation'
import type { Navigate } from './navigation'
import { Empty, Failure, Loading, PageTitle, Pagination, PanelTitle, Status } from './ui'

export const searchAlgorithms = [
  { stage: 4, title: '顺序查找', asl: '成功查找的平均比较次数' },
  { stage: 5, title: '折半查找', asl: '判定树的平均成功查找深度' },
  { stage: 6, title: '二叉排序树查找', asl: '成功查找的平均结点访问次数' },
  { stage: 7, title: 'B 树查找', asl: '成功查找的平均结点访问次数' },
  { stage: 8, title: '字典树前缀查找', asl: '完整英文名的平均字符数' },
  { stage: 9, title: '开放地址法散列查找', asl: '成功查找的平均探测次数' },
  { stage: 10, title: '链地址法散列查找', asl: '成功查找的平均链内比较次数' },
] as const

type Algorithm = (typeof searchAlgorithms)[number]

type Match = Stock & { historyCount: number }

interface SearchPage {
  query: string
  matched: boolean
  asl: number | null
  items: Match[]
  page: number
  pageSize: number
  total: number
}

interface SearchRun {
  data: SearchPage
  metrics: Metrics | null
}

interface SearchFailure {
  message: string
  query: string
  page: number
  metrics: Metrics | null
}

const resultPageSize = 20
const searchLabPath = '/stocks/search-lab'
const searchExamples = { exact: 'Demo Starbridge', prefix: 'Demo' }

export function SearchLab({ stage, go }: { stage: string | null; go: Navigate }) {
  const [query, setQuery] = useState('')
  const algorithm = searchAlgorithms.find((candidate) => String(candidate.stage) === stage) ?? searchAlgorithms[0]

  return (
    <>
      <PageTitle title="股票查找实验室">在当前股票工作副本上运行课程第 4～10 关的查找程序。</PageTitle>
      <div className="search-lab-grid">
        <section className="panel">
          <PanelTitle title="查找算法" />
          <fieldset className="search-algorithm-options">
            <legend className="sr-only">查找算法</legend>
            {searchAlgorithms.map((candidate) => (
              <label className="search-algorithm-option" key={candidate.stage}>
                <input
                  type="radio"
                  name="search-algorithm"
                  value={candidate.stage}
                  checked={algorithm.stage === candidate.stage}
                  aria-label={`第 ${candidate.stage} 关 ${candidate.title}`}
                  onChange={() => go(`${searchLabPath}?stage=${candidate.stage}`)}
                />
                <span className="search-stage">第 {candidate.stage} 关</span>
                <strong>{candidate.title}</strong>
              </label>
            ))}
          </fieldset>
        </section>
        <Experiment key={algorithm.stage} algorithm={algorithm} query={query} setQuery={setQuery} go={go} />
      </div>
    </>
  )
}

function Experiment({ algorithm, query, setQuery, go }: {
  algorithm: Algorithm
  query: string
  setQuery: (query: string) => void
  go: Navigate
}) {
  const [run, setRun] = useState<SearchRun | null>(null)
  const [failure, setFailure] = useState<SearchFailure | null>(null)
  const [busy, setBusy] = useState(false)
  const active = useRef<AbortController | null>(null)
  const inputId = useId()
  const helpId = useId()
  const prefix = algorithm.stage === 8

  useEffect(() => () => active.current?.abort(), [])

  async function execute(text: string, page: number) {
    if (active.current) return
    const controller = new AbortController()
    active.current = controller
    setBusy(true)
    setFailure(null)
    if (page === 1 && text !== run?.data.query) setRun(null)
    const parameters = new URLSearchParams({
      stage: String(algorithm.stage), q: text, page: String(page), pageSize: String(resultPageSize),
    })

    try {
      const response = await request<SearchPage>(`/api/search?${parameters}`, { signal: controller.signal })
      if (!controller.signal.aborted) setRun({ data: response.data, metrics: response.metrics })
    } catch (error) {
      if (!controller.signal.aborted) {
        setRun(null)
        setFailure({
          message: errorMessage(error), query: text, page,
          metrics: error instanceof ApiRequestError ? error.metrics : null,
        })
      }
    } finally {
      if (!controller.signal.aborted) {
        setBusy(false)
        active.current = null
      }
    }
  }

  function search(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    void execute(query, 1)
  }

  return (
    <div className="search-lab-run">
      <section className="panel">
        <PanelTitle title={algorithm.title} actions={<Status>{prefix ? '前缀查找' : '精确查找'}</Status>} />
        <form className="search-lab-form" onSubmit={search}>
          <div className="field">
            <label htmlFor={inputId}>{prefix ? '股票英文名前缀' : '完整股票英文名'}</label>
            <div className="search-entry-row">
              <input
                id={inputId}
                type="text"
                value={query}
                onChange={(event) => setQuery(event.target.value)}
                autoCapitalize="off"
                autoComplete="off"
                spellCheck={false}
                placeholder={`例如 ${prefix ? searchExamples.prefix : searchExamples.exact}`}
                aria-describedby={helpId}
              />
              <button className="button button-primary" type="submit" disabled={busy}>
                <Search size={17} aria-hidden="true" />{busy ? '正在查找…' : '运行查找'}
              </button>
            </div>
          </div>
          <p id={helpId}>保留大小写、空格和标点。{prefix && '留空可查找整棵字典树。'}</p>
        </form>
        <StageSource stage={algorithm.stage} />
      </section>

      <section className="panel" aria-label="查找结果">
        <PanelTitle title="查找结果" />
        {busy && <Loading>正在运行第 {algorithm.stage} 关原程序…</Loading>}
        {failure && (
          <>
            <Failure message={failure.message} retry={() => void execute(failure.query, failure.page)} />
            {failure.metrics && <p className="search-execution-error">本次进程耗时 {formatNumber(failure.metrics.durationMs)} ms</p>}
          </>
        )}
        {!busy && !failure && !run && <Empty>运行查找后查看结果。</Empty>}
        {run && <Results run={run} algorithm={algorithm} go={go} busy={busy} changePage={(page) => void execute(run.data.query, page)} />}
      </section>
    </div>
  )
}

const formatAsl = new Intl.NumberFormat('zh-CN', { minimumFractionDigits: 2, maximumFractionDigits: 2 })

function Results({ run, algorithm, go, busy, changePage }: {
  run: SearchRun
  algorithm: Algorithm
  go: Navigate
  busy: boolean
  changePage: (page: number) => void
}) {
  const { data, metrics } = run
  return (
    <>
      <div className="search-summary">
        <p className="search-submitted">
          已提交 <code>{data.query === '' ? '（空输入）' : `“${data.query}”`}</code>
        </p>
        <dl className="search-metrics">
          <div>
            <dt>命中股票</dt>
            <dd>{formatCount(data.total)}</dd>
          </div>
          <div>
            <dt>平均查找长度（ASL）</dt>
            <dd>{data.asl == null ? '—' : formatAsl.format(data.asl)}</dd>
            <small>{data.asl == null ? '原程序未输出 ASL' : algorithm.asl}</small>
          </div>
          <div>
            <dt><Clock3 size={15} aria-hidden="true" />本次进程耗时</dt>
            <dd>{metrics ? `${formatNumber(metrics.durationMs)} ms` : '—'}</dd>
            <small>包含原程序读取数据和输出的时间</small>
          </div>
        </dl>
      </div>
      {data.matched && <div role="status" className="sr-only">查找命中 {formatCount(data.total)} 支股票，第 {data.page} 页。</div>}
      {!data.matched ? <div role="status"><Empty>未找到匹配的股票。</Empty></div> : data.items.length === 0 ? (
        <Empty>该页没有结果，可以返回前一页。</Empty>
      ) : (
        <div className="table-scroll search-match-table" tabIndex={0} role="region" aria-label="查找结果表格">
          <table aria-label="股票查找结果">
            <thead><tr><th scope="col">股票代码</th><th scope="col">股票简称</th><th scope="col">英文名</th><th scope="col">交易所</th><th scope="col">日行情条数</th></tr></thead>
            <tbody>
              {data.items.map((stock) => (
                <tr key={stock.code}>
                  <th scope="row"><code className="stock-code">{stock.code}</code></th>
                  <td><Link className="table-link" to={`/stocks/${encodeURIComponent(stock.code)}`} go={go}>{stock.shortName || stock.code}</Link></td>
                  <td className="search-english-name">{stock.englishName || '—'}</td>
                  <td>{stock.exchange || '—'}</td>
                  <td className="tabular-nums">{formatCount(stock.historyCount)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
      {data.total > data.pageSize && (
        <Pagination label="查找结果分页" page={data.page} size={data.pageSize} total={data.total} change={changePage} busy={busy} />
      )}
    </>
  )
}
