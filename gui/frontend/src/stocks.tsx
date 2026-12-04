import { CheckCircle2, ChevronRight, ListOrdered, RotateCcw, Search } from 'lucide-react'
import { useDeferredValue, useState } from 'react'
import type { FormEvent } from 'react'
import { errorMessage, formatCount, request, useRequest } from './api'
import type { Metrics, Stock, StockPage } from './api'
import { StageSource } from './course-source'
import { publicDemo } from './deployment'
import { Link } from './navigation'
import type { Navigate, Theme } from './navigation'
import { StockDetail } from './stock-detail'
import { Dialog, Empty, Failure, Loading, PageTitle, Pagination, Select } from './ui'

const pageSize = 15
const defaultFilters = { q: '', city: '', industry: '', exchange: '' }

interface PositionResult {
  stock: Stock
  metrics: Metrics | null
}

export function StockWorkspace({ code, openPosition, go, theme }: { code?: string; openPosition: boolean; go: Navigate; theme: Theme }) {
  const [version, setVersion] = useState(0)
  const [page, setPage] = useState(1)
  const [filters, setFilters] = useState(defaultFilters)
  const [position, setPosition] = useState('')
  const [positionResult, setPositionResult] = useState<PositionResult | null>(null)
  const [showPosition, setShowPosition] = useState(false)
  const [querying, setQuerying] = useState(false)
  const [positionError, setPositionError] = useState('')
  const [reset, setReset] = useState(false)
  const [resetting, setResetting] = useState(false)
  const [resetError, setResetError] = useState('')
  const [notice, setNotice] = useState('')
  const search = useDeferredValue(filters.q)
  const positionVisible = showPosition || openPosition

  function updateFilter(key: keyof typeof defaultFilters, value: string) {
    setFilters((current) => ({ ...current, [key]: value }))
    setPage(1)
  }

  function clearFilters() {
    setFilters(defaultFilters)
    setPage(1)
  }

  async function queryPosition(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    setPositionError('')
    if (!/^[1-9]\d*$/.test(position.trim())) {
      setPositionError('请输入从 1 开始的顺序表位置。')
      return
    }
    setQuerying(true)
    try {
      const { data, metrics } = await request<Stock>(`/api/stocks/position/${position.trim()}?pageSize=1`)
      setPositionResult({ stock: data, metrics })
      setNotice('')
      go(`/stocks/${encodeURIComponent(data.code)}`)
    } catch (error) {
      setPositionError(errorMessage(error))
    } finally {
      setQuerying(false)
    }
  }

  function dataChanged(message: string) {
    setPositionResult(null)
    setVersion((value) => value + 1)
    setNotice(message)
  }

  async function resetData() {
    setResetError('')
    setResetting(true)
    try {
      const { data } = await request<{ stockCount: number }>('/api/system/reset-data', { method: 'POST' })
      clearFilters()
      dataChanged(`已恢复原始数据，共 ${formatCount(data.stockCount)} 支股票。`)
      setReset(false)
    } catch (error) {
      setResetError(errorMessage(error))
    } finally {
      setResetting(false)
    }
  }

  return (
    <>
      {notice && <div className="alert alert-success" role="status"><CheckCircle2 size={19} aria-hidden="true" />{notice}</div>}
      {code ? (
        <StockDetail
          key={code}
          code={code}
          positionResult={positionResult?.stock.code === code ? positionResult : null}
          theme={theme}
          go={go}
          change={dataChanged}
          remove={(message) => {
            dataChanged(message)
            setPage(1)
            go('/stocks')
          }}
        />
      ) : (
        <>
          <PageTitle title="股票信息管理" actions={
            <>
              {!publicDemo && <button type="button" className="button" onClick={() => { setResetError(''); setReset(true) }}><RotateCcw size={17} aria-hidden="true" />恢复原始数据</button>}
              <button type="button" className="button button-primary" aria-expanded={positionVisible} aria-controls="position-query" onClick={() => {
                if (openPosition) go('/stocks')
                setShowPosition(!positionVisible)
              }}><ListOrdered size={18} aria-hidden="true" />按位置查询</button>
            </>
          }>{publicDemo ? '查询合成股票档案与历史行情。' : '查询、修改与删除工作副本中的股票基本信息。'}</PageTitle>

          {positionVisible && (
            <section className="panel position-panel" id="position-query">
              <div><h2>顺序表位置查询</h2><p>第 1 关 · 位置从 1 开始</p></div>
              <form onSubmit={queryPosition} className="position-form">
                <label className="field">顺序表位置<input inputMode="numeric" value={position} onChange={(event) => setPosition(event.target.value)} required /></label>
                <button type="submit" className="button button-primary" disabled={querying}>{querying ? '正在查询…' : '查询股票'}</button>
              </form>
              {positionError && <Failure message={positionError} />}
            </section>
          )}

          <StageSource stage={1} />
          <StockDirectory
            version={version}
            page={page}
            setPage={setPage}
            filters={filters}
            search={search}
            updateFilter={updateFilter}
            clear={clearFilters}
            go={(path) => { setPositionResult(null); setNotice(''); go(path) }}
          />
        </>
      )}

      {!publicDemo && reset && (
        <Dialog title="恢复原始数据" busy={resetting} close={() => setReset(false)}>
          <p>恢复将使用课程原始数据替换当前工作副本。此前的删除与公司全称修改将被清除。</p>
          {resetError && <Failure message={resetError} />}
          <div className="dialog-actions">
            <button type="button" className="button" disabled={resetting} onClick={() => setReset(false)} autoFocus>取消</button>
            <button type="button" className="button button-danger" disabled={resetting} onClick={resetData}>{resetting ? '正在恢复…' : '确认恢复'}</button>
          </div>
        </Dialog>
      )}
    </>
  )
}

function StockDirectory({ version, page, setPage, filters, search, updateFilter, clear, go }: {
  version: number
  page: number
  setPage: (page: number) => void
  filters: typeof defaultFilters
  search: string
  updateFilter: (key: keyof typeof defaultFilters, value: string) => void
  clear: () => void
  go: Navigate
}) {
  const [attempt, setAttempt] = useState(0)
  const query = new URLSearchParams({ ...filters, q: search.trim(), page: String(page), pageSize: String(pageSize) })
  const stocks = useRequest<StockPage>(`/api/stocks?${query}`, version + attempt)
  const [cachedOptions, setCachedOptions] = useState<StockPage['filters'] | null>(null)
  // Keep a selected filter in place while its replacement results are loading.
  const received = stocks.data?.filters
  if (received && received !== cachedOptions) setCachedOptions(received)
  const options = received || cachedOptions
  const active = Object.values(filters).some(Boolean)

  return (
    <section className="panel directory-panel">
      <div className="directory-heading">
        <div><h2>股票列表</h2><p>{stocks.data ? `共 ${formatCount(stocks.data.total)} 支股票` : '当前工作数据'}</p></div>
        {active && <button type="button" className="button button-small" onClick={clear}>清除筛选</button>}
      </div>
      <div className="filter-bar">
        <label className="field search-field">搜索股票<span><Search size={16} aria-hidden="true" /><input type="search" placeholder="输入代码、简称或英文名" value={filters.q} onChange={(event) => updateFilter('q', event.target.value)} /></span></label>
        <div className="field">
          <label htmlFor="stock-city-filter">城市</label>
          <Select id="stock-city-filter" value={filters.city} onChange={(event) => updateFilter('city', event.target.value)}>
            <option value="">所有城市</option>{options?.cities.map((city) => <option key={city}>{city}</option>)}
          </Select>
        </div>
        <div className="field">
          <label htmlFor="stock-industry-filter">行业</label>
          <Select id="stock-industry-filter" value={filters.industry} onChange={(event) => updateFilter('industry', event.target.value)}>
            <option value="">所有行业</option>{options?.industries.map((industry) => <option key={industry}>{industry}</option>)}
          </Select>
        </div>
        <div className="field">
          <label htmlFor="stock-exchange-filter">交易所</label>
          <Select id="stock-exchange-filter" value={filters.exchange} onChange={(event) => updateFilter('exchange', event.target.value)}>
            <option value="">所有交易所</option>{options?.exchanges.map((exchange) => <option key={exchange}>{exchange}</option>)}
          </Select>
        </div>
      </div>

      <div aria-busy={stocks.loading}>
        {stocks.loading && <Loading>正在加载股票列表…</Loading>}
        {stocks.error && <Failure message={stocks.error} retry={() => setAttempt((value) => value + 1)} />}
        {stocks.data && (
          <>
            {stocks.data.items.length > 0 ? (
              <div className="table-scroll" tabIndex={0} role="region" aria-label="股票列表表格">
                <table aria-label="股票列表">
                  <thead><tr><th scope="col">位置</th><th scope="col">代码</th><th scope="col">股票简称</th><th scope="col">英文名</th><th scope="col">城市</th><th scope="col">行业</th><th scope="col">交易所</th><th scope="col"><span className="sr-only">详情</span></th></tr></thead>
                  <tbody>
                    {stocks.data.items.map((stock) => (
                      <tr key={stock.code}>
                        <td className="stock-position tabular-nums">{stock.position}</td>
                        <td><code className="stock-code">{stock.code}</code></td>
                        <td><Link to={`/stocks/${encodeURIComponent(stock.code)}`} go={go} className="table-link">{stock.shortName}</Link></td>
                        <td>{stock.englishName || '—'}</td>
                        <td>{stock.city || '—'}</td>
                        <td>{stock.industry || '—'}</td>
                        <td><span className="tag">{stock.exchange || '—'}</span></td>
                        <td><Link to={`/stocks/${encodeURIComponent(stock.code)}`} go={go} className="table-open" label={`查看${stock.shortName}详情`}><ChevronRight size={18} aria-hidden="true" /></Link></td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            ) : <Empty>{active ? '没有符合筛选条件的股票。' : '当前工作数据没有股票。'}</Empty>}
            <Pagination page={stocks.data.page} size={stocks.data.pageSize} total={stocks.data.total} change={setPage} label="股票列表分页" />
          </>
        )}
      </div>
    </section>
  )
}
