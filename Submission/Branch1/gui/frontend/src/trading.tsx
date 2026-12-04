import { Clock3, Play } from 'lucide-react'
import { useEffect, useId, useRef, useState } from 'react'
import type { FormEvent } from 'react'
import { ApiRequestError, errorMessage, formatCount, formatDecimalText, formatNumber, request, useRequest } from './api'
import type { Metrics, Stock } from './api'
import { StageSource } from './course-source'
import { Link } from './navigation'
import type { Navigate } from './navigation'
import { Empty, Failure, Loading, PageTitle, Pagination, PanelTitle, Status } from './ui'

export const tradingAlgorithms = [
  { stage: 11, title: '直接插入排序', input: '交易日期', order: '成交量升序' },
  { stage: 12, title: '快速排序', input: '交易日期、城市', order: '成交量升序' },
  { stage: 13, title: '堆排序', input: '行业编码、交易日期', order: '成交量降序 · 前三名' },
  { stage: 14, title: '归并排序', input: '行业编码', order: '当日总成交量升序' },
] as const

type Algorithm = (typeof tradingAlgorithms)[number]

interface Filter {
  date: string
  city: string
  industryCode: string
}

interface TradingOptions {
  cities: string[]
  industryCodes: string[]
}

interface VolumeRow {
  rank: number
  date: string
  volume: number
  volumeText: string
}

interface TradingPage {
  query: Partial<Filter>
  kcn: number
  rmn: number
  page: number
  pageSize: number
  total: number
}

type TradingResult = TradingPage & (
  { mode: 'stock'; items: (VolumeRow & { stock: Stock })[] }
  | { mode: 'daily'; items: VolumeRow[] }
)

interface Run {
  data: TradingResult
  metrics: Metrics | null
}

interface RunFailure {
  query: Partial<Filter>
  page: number
  message: string
  metrics: Metrics | null
}

const pageSize = 12
const emptyFilter = { date: '', city: '', industryCode: '' }

export function TradingStatistics({ stage, go }: { stage: string | null; go: Navigate }) {
  const algorithm = tradingAlgorithms.find((candidate) => String(candidate.stage) === stage) ?? tradingAlgorithms[0]
  const [filter, setFilter] = useState(emptyFilter)
  const options = useRequest<TradingOptions>('/api/trading/options')

  return (
    <>
      <PageTitle title="股票交易统计">按日期、城市或行业统计课程日行情成交量。</PageTitle>
      <section className="panel">
        <PanelTitle title="统计算法" />
        <fieldset className="trading-algorithms">
          <legend className="sr-only">统计算法</legend>
          {tradingAlgorithms.map((candidate) => (
            <label className="trading-algorithm" key={candidate.stage}>
              <input
                type="radio"
                name="trading-algorithm"
                aria-label={`第 ${candidate.stage} 关 ${candidate.title}`}
                checked={candidate.stage === algorithm.stage}
                onChange={() => go(`/trading?stage=${candidate.stage}`)}
              />
              <span>
                <small>第 {candidate.stage} 关</small>
                <strong>{candidate.title}</strong>
                <span>{candidate.input}</span>
              </span>
            </label>
          ))}
        </fieldset>
        <StageSource key={algorithm.stage} stage={algorithm.stage} />
      </section>
      <TradingExperiment key={algorithm.stage} algorithm={algorithm} filter={filter} setFilter={setFilter} options={options} go={go} />
    </>
  )
}

function TradingExperiment({ algorithm, filter, setFilter, options, go }: {
  algorithm: Algorithm
  filter: Filter
  setFilter: (filter: Filter) => void
  options: { data: TradingOptions | null; error: string | null }
  go: Navigate
}) {
  const [run, setRun] = useState<Run | null>(null)
  const [failure, setFailure] = useState<RunFailure | null>(null)
  const [busy, setBusy] = useState(false)
  const active = useRef<AbortController | null>(null)
  const cityOptionsId = useId()
  const industryOptionsId = useId()
  const resultsTitleId = useId()
  const needsDate = algorithm.stage !== 14
  const needsCity = algorithm.stage === 12
  const needsIndustry = algorithm.stage >= 13

  useEffect(() => () => active.current?.abort(), [])

  async function execute(query: Partial<Filter>, page: number) {
    if (active.current) return
    const controller = new AbortController()
    active.current = controller
    setBusy(true)
    setFailure(null)
    const parameters = new URLSearchParams({
      ...query, stage: String(algorithm.stage), page: String(page), pageSize: String(pageSize),
    })
    try {
      const response = await request<TradingResult>(`/api/trading?${parameters}`, { signal: controller.signal })
      if (!controller.signal.aborted) setRun({ data: response.data, metrics: response.metrics })
    } catch (error) {
      if (!controller.signal.aborted) {
        setRun(null)
        setFailure({ query, page, message: errorMessage(error), metrics: error instanceof ApiRequestError ? error.metrics : null })
      }
    } finally {
      if (!controller.signal.aborted) {
        active.current = null
        setBusy(false)
      }
    }
  }

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    const query: Partial<Filter> = {}
    if (needsDate) query.date = filter.date
    if (needsCity) query.city = filter.city
    if (needsIndustry) query.industryCode = filter.industryCode
    setRun(null)
    void execute(query, 1)
  }

  function useExample() {
    setFilter({
      date: needsDate ? '2025-10-22' : filter.date,
      city: needsCity ? '上海市' : filter.city,
      industryCode: needsIndustry ? (algorithm.stage === 13 ? 'C32' : 'C36') : filter.industryCode,
    })
  }

  return (
    <>
      <section className="panel">
        <PanelTitle title="统计条件" actions={<Status>{algorithm.order}</Status>} />
        <form className="trading-form" onSubmit={submit}>
          <div className="trading-fields">
            {needsIndustry && (
              <label className="field">
                行业编码
                <input type="text" required list={industryOptionsId} value={filter.industryCode}
                  onChange={(event) => setFilter({ ...filter, industryCode: event.target.value })}
                  placeholder="例如 C36" autoComplete="off" spellCheck={false} />
              </label>
            )}
            {needsDate && (
              <label className="field">
                交易日期
                <input type="date" required value={filter.date}
                  onChange={(event) => setFilter({ ...filter, date: event.target.value })} />
              </label>
            )}
            {needsCity && (
              <label className="field">
                城市
                <input type="text" required list={cityOptionsId} value={filter.city}
                  onChange={(event) => setFilter({ ...filter, city: event.target.value })}
                  placeholder="例如上海市" autoComplete="off" spellCheck={false} />
              </label>
            )}
          </div>
          {needsCity && <datalist id={cityOptionsId}>{options.data?.cities.map((city) => <option key={city} value={city} />)}</datalist>}
          {needsIndustry && <datalist id={industryOptionsId}>{options.data?.industryCodes.map((code) => <option key={code} value={code} />)}</datalist>}
          <div className="actions">
            <button type="button" className="button" onClick={useExample} disabled={busy}>填入课程样例</button>
            <button type="submit" className="button button-primary" disabled={busy}>
              <Play size={17} aria-hidden="true" />{busy ? '统计中…' : '运行统计'}
            </button>
          </div>
          {options.error && (needsCity || needsIndustry) && <p className="trading-options-error">候选值暂不可用，可直接输入。</p>}
        </form>
      </section>

      <section className="panel" aria-labelledby={resultsTitleId} aria-busy={busy}>
        <header className="panel-heading">
          <h2 id={resultsTitleId}>{algorithm.stage === 14 ? '行业日汇总' : algorithm.stage === 13 ? '成交量前三名' : '成交量排序结果'}</h2>
        </header>
        {busy && <Loading>正在运行第 {algorithm.stage} 关原程序…</Loading>}
        {failure && (
          <>
            <Failure message={failure.message} retry={() => void execute(failure.query, failure.page)} />
            {failure.metrics && <p className="trading-execution-error">本次进程耗时 {formatNumber(failure.metrics.durationMs)} ms</p>}
          </>
        )}
        {!busy && !failure && !run && <Empty>填写统计条件后运行统计。</Empty>}
        {run && <TradingResults run={run} algorithm={algorithm} go={go} busy={busy} changePage={(page) => void execute(run.data.query, page)} />}
      </section>
    </>
  )
}

function TradingResults({ run, algorithm, go, busy, changePage }: {
  run: Run
  algorithm: Algorithm
  go: Navigate
  busy: boolean
  changePage: (page: number) => void
}) {
  const { data, metrics } = run
  const daily = data.mode === 'daily'
  const topThree = algorithm.stage === 13
  const maximum = Math.max(0, ...data.items.map((row) => Math.abs(row.volume)))

  function volumeCell(row: VolumeRow) {
    const percentage = maximum === 0 ? 0 : Math.abs(row.volume) / maximum * 100
    return (
      <div className="trading-volume">
        <span className="trading-volume-track" aria-hidden="true"><span style={{ width: `${percentage}%` }} /></span>
        <span className="tabular-nums">{formatDecimalText(row.volumeText)}</span>
      </div>
    )
  }

  return (
    <>
      <div className="trading-summary">
        <div className="trading-applied" aria-label="本次统计条件">
          {data.query.date && <span className="tag">日期 {data.query.date}</span>}
          {data.query.city && <span className="tag">城市 {data.query.city}</span>}
          {data.query.industryCode && <span className="tag">行业 {data.query.industryCode}</span>}
          {daily && <span className="tag">全部交易日</span>}
        </div>
        <dl className="trading-metrics">
          <div><dt>{daily ? '汇总交易日' : topThree ? '榜单股票' : '匹配股票'}</dt><dd>{formatCount(data.total)}</dd></div>
          <div><dt>KCN</dt><dd>{formatCount(data.kcn)}</dd><small>关键字比较次数</small></div>
          <div><dt>RMN</dt><dd>{formatCount(data.rmn)}</dd><small>记录移动次数</small></div>
          <div><dt><Clock3 size={15} aria-hidden="true" />本次进程耗时</dt><dd>{metrics ? `${formatNumber(metrics.durationMs)} ms` : '—'}</dd><small>包含读取、统计和输出</small></div>
        </dl>
      </div>
      {data.total === 0 ? <div role="status"><Empty>所选条件下没有成交量记录。</Empty></div> : data.items.length === 0 ? (
        <Empty>这一页没有结果，可返回第一页。</Empty>
      ) : (
        <div className="table-scroll trading-table" tabIndex={0} role="region" aria-label="成交量结果表格">
          <p className="sr-only" role="status">共 {formatCount(data.total)} 条结果，第 {data.page} 页。</p>
          <table aria-label={daily ? '行业日汇总结果' : '股票成交量结果'}>
            <thead>
              <tr>
                <th scope="col">{topThree ? '名次' : '顺序'}</th>
                <th scope="col">{daily ? '交易日期' : '股票'}</th>
                <th scope="col" className="trading-volume-heading">
                  {daily ? '当日总成交量' : '成交量'}
                  <small>条形按本页缩放</small>
                </th>
                {!daily && <><th scope="col">城市</th><th scope="col">行业编码</th></>}
              </tr>
            </thead>
            <tbody>
              {data.mode === 'daily' ? data.items.map((row) => (
                <tr key={row.date}>
                  <td className="stock-position tabular-nums">{row.rank}</td>
                  <th scope="row" className="tabular-nums">{row.date}</th>
                  <td>{volumeCell(row)}</td>
                </tr>
              )) : data.items.map((row) => (
                <tr key={row.stock.code}>
                  <td><span className={topThree ? 'trading-rank tabular-nums' : 'stock-position tabular-nums'}>{row.rank}</span></td>
                  <th scope="row">
                    <div className="trading-stock">
                      <Link className="table-link" to={`/stocks/${encodeURIComponent(row.stock.code)}`} go={go}>{row.stock.shortName || row.stock.code}</Link>
                      <code className="stock-code">{row.stock.code}</code>
                    </div>
                  </th>
                  <td>{volumeCell(row)}</td>
                  <td>{row.stock.city || '—'}</td>
                  <td>{row.stock.industryCode || '—'}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
      {data.page > 1 && data.items.length === 0 ? (
        <div className="pagination"><button type="button" className="button" disabled={busy} onClick={() => changePage(1)}>返回第一页</button></div>
      ) : data.total > data.pageSize && (
        <Pagination label="成交量结果分页" page={data.page} size={data.pageSize} total={data.total} change={changePage} busy={busy} />
      )}
    </>
  )
}
