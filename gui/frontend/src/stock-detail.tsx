import { ArrowLeft, PencilLine, Trash2 } from 'lucide-react'
import { lazy, Suspense, useState } from 'react'
import type { FormEvent } from 'react'
import { errorMessage, formatCount, formatNumber, request, useRequest } from './api'
import type { HistoryPage, Metrics, Stock } from './api'
import { StageSource } from './course-source'
import { publicDemo } from './deployment'
import { Link } from './navigation'
import type { Navigate, Theme } from './navigation'
import { Dialog, Empty, Failure, Loading, PageTitle, Pagination, PanelTitle } from './ui'

const HistoryChart = lazy(() => import('./history-chart'))
const chartPageSize = 500
const tablePageSize = 10

const shortFields: [keyof Stock, string][] = [
  ['code', '股票代码'], ['shortName', '股票简称'], ['englishName', '英文名'], ['exchange', '上市交易所'],
  ['industryCode', '行业编码'], ['industry', '行业大类'], ['subIndustry', '行业二级类'], ['listingDate', '上市日期'],
  ['province', '省份'], ['city', '城市'], ['legalRepresentative', '法人'], ['website', '网址'], ['email', '邮箱'], ['phone', '电话'],
]

const longFields: [keyof Stock, string][] = [
  ['companyName', '公司全称'], ['address', '地址'], ['mainBusiness', '主营业务'], ['businessScope', '经营范围'],
]

export function StockDetail({ code, positionResult, theme, go, change, remove }: {
  code: string
  positionResult: { stock: Stock; metrics: Metrics | null } | null
  theme: Theme
  go: Navigate
  change: (message: string) => void
  remove: (message: string) => void
}) {
  const [attempt, setAttempt] = useState(0)
  const [action, setAction] = useState<'edit' | 'delete' | null>(null)
  const [edited, setEdited] = useState<Stock | null>(null)
  const endpoint = `/api/stocks/${encodeURIComponent(code)}`
  const result = useRequest<Stock>(endpoint, attempt)
  const stock = edited || positionResult?.stock || result.data

  const back = <Link to="/stocks" go={go} className="back-link text-link"><ArrowLeft size={16} aria-hidden="true" />返回股票列表</Link>

  if (!stock) {
    return (
      <>
        <div className="detail-header">
          {back}
          <PageTitle title="股票详情" />
        </div>
        {result.loading && <Loading>正在读取股票详情…</Loading>}
        {result.error && <Failure message={result.error} retry={() => setAttempt((value) => value + 1)} />}
      </>
    )
  }

  const metrics = positionResult?.metrics
  return (
    <>
      <div className="detail-header">
        {back}
        <PageTitle title={stock.shortName} actions={!publicDemo && (
          <>
            <button type="button" className="button" onClick={() => setAction('edit')}><PencilLine size={17} aria-hidden="true" />修改公司全称</button>
            <button type="button" className="button button-outline-danger" onClick={() => setAction('delete')}><Trash2 size={17} aria-hidden="true" />删除股票</button>
          </>
        )}>{stock.companyName}</PageTitle>
        <div className="stock-tags">
          <code className="stock-code">{stock.code}</code>
          <span className="tag">{stock.exchange}</span>
          <span className="tag">顺序表位置 {stock.position}</span>
          {metrics && <span className="tag algorithm-metric">第 {metrics.stage} 关 · {formatNumber(metrics.durationMs)} ms</span>}
        </div>
      </div>
      <section aria-label="股票档案维护源码">
        <StageSource stage={2} />
        <StageSource stage={3} />
      </section>
      <div className="detail-layout">
        <StockHistory endpoint={endpoint} theme={theme} />
        <StockProfile stock={stock} />
      </div>
      {!publicDemo && action && <StockAction action={action} stock={stock} endpoint={endpoint} close={() => setAction(null)} change={(record) => {
        setEdited(record)
        change(`已修改 ${stock.shortName} 的公司全称。`)
      }} remove={remove} />}
    </>
  )
}

function StockProfile({ stock }: { stock: Stock }) {
  return (
    <section className="panel stock-profile">
      <PanelTitle title="股票基本信息" />
      <dl className="stock-fields">
        {shortFields.map(([key, label]) => <div key={key}><dt>{label}</dt><dd>{stock[key] || '—'}</dd></div>)}
        {longFields.map(([key, label]) => <div className="stock-field-full" key={key}><dt>{label}</dt><dd>{stock[key] || '—'}</dd></div>)}
      </dl>
    </section>
  )
}

function StockAction({ action, stock, endpoint, close, change, remove }: {
  action: 'edit' | 'delete'
  stock: Stock
  endpoint: string
  close: () => void
  change: (stock: Stock) => void
  remove: (message: string) => void
}) {
  const editing = action === 'edit'
  const [name, setName] = useState(stock.companyName)
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState('')

  async function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    setBusy(true)
    setError('')
    try {
      if (editing) {
        const { data } = await request<Stock>(endpoint, {
          method: 'PATCH',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ companyName: name }),
        })
        close()
        change(data)
      } else {
        await request<Stock>(endpoint, { method: 'DELETE' })
        close()
        remove(`已删除 ${stock.shortName}（${stock.code}）。`)
      }
    } catch (error) {
      setError(errorMessage(error))
    } finally {
      setBusy(false)
    }
  }

  return (
    <Dialog title={editing ? '修改公司全称' : '删除股票'} busy={busy} close={close}>
      <form onSubmit={submit}>
        <p>{editing ? `${stock.shortName}（${stock.code}）` : `将 ${stock.shortName}（${stock.code}）从当前工作副本中删除？`}</p>
        {editing && <label className="field">公司全称<input value={name} onChange={(event) => setName(event.target.value)} disabled={busy} autoFocus /></label>}
        {error && <Failure message={error} />}
        <div className="dialog-actions">
          <button type="button" className="button" onClick={close} disabled={busy} autoFocus={!editing}>取消</button>
          <button type="submit" className={`button ${editing ? 'button-primary' : 'button-danger'}`} disabled={busy || (editing && name === stock.companyName)}>
            {busy ? '正在处理…' : editing ? '保存修改' : '确认删除'}
          </button>
        </div>
      </form>
    </Dialog>
  )
}

const emptyRange = { from: '', to: '' }

function StockHistory({ endpoint, theme }: { endpoint: string; theme: Theme }) {
  const [range, setRange] = useState(emptyRange)
  const [applied, setApplied] = useState(emptyRange)
  const [rangeError, setRangeError] = useState('')
  const [page, setPage] = useState(1)
  const [tablePage, setTablePage] = useState(1)
  const [retry, setRetry] = useState(0)
  const query = new URLSearchParams({ page: String(page), pageSize: String(chartPageSize) })
  if (applied.from) query.set('from', applied.from)
  if (applied.to) query.set('to', applied.to)
  const history = useRequest<HistoryPage>(`${endpoint}/history?${query}`, retry)

  function applyRange(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    if (range.from && range.to && range.from > range.to) {
      setRangeError('开始日期必须早于或等于结束日期。')
      return
    }
    setRangeError('')
    setApplied(range)
    setPage(1)
    setTablePage(1)
  }

  function resetRange() {
    setRangeError('')
    setRange(emptyRange)
    setApplied(emptyRange)
    setPage(1)
    setTablePage(1)
  }

  return (
    <section className="panel history-panel">
      <PanelTitle title="历史行情">
        课程日行情{history.data ? ` · ${formatCount(history.data.total)} 条记录` : ''}
      </PanelTitle>
      <form onSubmit={applyRange} className="date-filters">
        <label className="field">开始日期<input type="date" value={range.from} onChange={(event) => setRange({ ...range, from: event.target.value })} /></label>
        <label className="field">结束日期<input type="date" value={range.to} onChange={(event) => setRange({ ...range, to: event.target.value })} /></label>
        <div className="actions">
          <button type="submit" className="button button-primary">筛选行情</button>
          {(range.from || range.to || applied.from || applied.to) && <button type="button" className="button" onClick={resetRange}>清除日期</button>}
        </div>
      </form>
      {rangeError && <Failure message={rangeError} />}
      {history.loading && <Loading>正在读取每日行情…</Loading>}
      {history.error && <Failure message={history.error} retry={() => setRetry((value) => value + 1)} />}
      {history.data && !history.data.items.length && <Empty>{applied.from || applied.to ? '所选日期范围内没有行情记录。' : '该股票暂无历史行情。'}</Empty>}
      {history.data && history.data.items.length > 0 && (
        <>
          <Suspense fallback={<Loading>正在绘制行情…</Loading>}><HistoryChart points={history.data.items} theme={theme} /></Suspense>
          {history.data.total > history.data.pageSize && <Pagination page={page} size={chartPageSize} total={history.data.total} change={(next) => {
            setPage(next)
            setTablePage(1)
          }} label="行情数据分页" />}
          <HistoryTable items={history.data.items} page={tablePage} change={setTablePage} />
        </>
      )}
    </section>
  )
}

function percent(value: string) {
  if (/^[+-]?\d+(\.\d+)?$/.test(value.trim())) return `${value}%`
  return value || '—'
}

function HistoryTable({ items, page, change }: { items: HistoryPage['items']; page: number; change: (page: number) => void }) {
  const rows = [...items].sort((first, second) => second.date.localeCompare(first.date)).slice((page - 1) * tablePageSize, page * tablePageSize)
  return (
    <div className="history-table">
      <h3>历史行情记录</h3>
      <div className="table-scroll" tabIndex={0} role="region" aria-label="历史行情记录表格">
        <table aria-label="历史行情记录" className="numerical-table tabular-nums">
          <thead><tr><th scope="col">日期</th><th scope="col">开盘价</th><th scope="col">收盘价</th><th scope="col">最高价</th><th scope="col">最低价</th><th scope="col">成交量</th><th scope="col">成交额</th><th scope="col">换手率</th><th scope="col">涨跌幅</th><th scope="col">涨跌额</th></tr></thead>
          <tbody>
            {rows.map((row) => (
              <tr key={row.date}>
                <th scope="row">{row.date}</th>
                <td>{formatNumber(row.open)}</td><td>{formatNumber(row.close)}</td><td>{formatNumber(row.high)}</td><td>{formatNumber(row.low)}</td>
                <td>{formatNumber(row.volume)}</td><td>{formatNumber(row.turnover)}</td><td>{percent(row.turnoverRate)}</td>
                <td className={row.change < 0 ? 'price-down' : row.change > 0 ? 'price-up' : ''}>{percent(row.changePercent)}</td><td>{formatNumber(row.change)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      <Pagination page={page} size={tablePageSize} total={items.length} change={change} label="历史行情表格分页" />
    </div>
  )
}
