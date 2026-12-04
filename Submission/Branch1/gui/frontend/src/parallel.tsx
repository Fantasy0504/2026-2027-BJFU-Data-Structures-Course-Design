import { Play } from 'lucide-react'
import { useEffect, useId, useRef, useState } from 'react'
import type { FormEvent, ReactNode } from 'react'
import { ApiRequestError, errorMessage, formatCount, formatDecimalText, formatNumber, request, useRequest } from './api'
import type { Metrics } from './api'
import { StageSource } from './course-source'
import { publicDemo } from './deployment'
import type { Navigate } from './navigation'
import { Empty, Failure, Loading, PageTitle, PanelTitle, Select, Status } from './ui'

export const parallelAlgorithms = [
  { stage: 15, title: '顺序表并行评估', detail: '分区求和与归约', cpuTiming: 'CPU 求和均值' },
  { stage: 16, title: '二叉树并行评估', detail: '子树和与前缀和', cpuTiming: 'CPU 树计算均值' },
] as const

type Algorithm = (typeof parallelAlgorithms)[number]

interface TradeResult {
  volumeShares: string
  turnoverUsd: string
  vwapUsd: string
  decision: '投资成功' | '投资失败'
  prefixTrades: number
  inputTrades: number
  paddedLeaves: number | null
}

interface Timings {
  warmup: number
  repeat: number
  readUs: number
  filterUs: number
}

interface CpuAnalysis {
  tradeId: number
  result: TradeResult | null
  timings: Timings & { computeAverageUs: number | null; serialAverageUs: number | null }
}

interface ArchivedAnalysis {
  tradeId: number
  case: string
  result: TradeResult
  cores: { requested: number; used: number; active: number }
  timings: Timings & {
    kernelWallAverageUs: number
    processUs: number
    hostToDeviceUs: number
    deviceToHostAverageUs: number
    profileKernelUs: number | null
  }
  source: { environment: string; benchmarkCsv: string; deviceCsv: string }
}

const caseNames: Record<string, string> = {
  course_example: '任务书样例',
  first_trade: '同日首笔',
  equal_after_first: '成交价等于 VWAP',
  below_vwap: '成交价低于 VWAP',
  uneven_partitions: '35 笔分块',
  largest_stock_day: '成交笔数最多的股票日',
  notebook_default: 'Notebook 运行样例',
  notebook_performance: 'Notebook 性能样例',
}

const Experiment = publicDemo ? ParallelExperiment : ArchivedParallelExperiment

export function ParallelAnalysis({ stage, go }: { stage: string | null; go: Navigate }) {
  const algorithm = parallelAlgorithms.find((candidate) => String(candidate.stage) === stage) ?? parallelAlgorithms[0]
  const [tradeId, setTradeId] = useState('900000001')

  return (
    <>
      <PageTitle title="并行计算分析">
        在合成逐笔成交数据上运行本机 CPU 实验。
      </PageTitle>
      <section className="panel">
        <PanelTitle title="并行计算实验" />
        <fieldset className="trading-algorithms parallel-algorithms">
          <legend className="sr-only">并行计算实验</legend>
          {parallelAlgorithms.map((candidate) => (
            <label className="trading-algorithm" key={candidate.stage}>
              <input
                type="radio"
                name="parallel-stage"
                aria-label={`第 ${candidate.stage} 关 ${candidate.title}`}
                checked={candidate.stage === algorithm.stage}
                onChange={() => go(`/parallel?stage=${candidate.stage}`)}
              />
              <span><small>第 {candidate.stage} 关</small><strong>{candidate.title}</strong><span>{candidate.detail}</span></span>
            </label>
          ))}
        </fieldset>
        <StageSource key={algorithm.stage} stage={algorithm.stage} />
      </section>
      <Experiment key={algorithm.stage} algorithm={algorithm} tradeId={tradeId} setTradeId={setTradeId} />
    </>
  )
}

interface ExperimentProps {
  algorithm: Algorithm
  tradeId: string
  setTradeId: (id: string) => void
}

function ArchivedParallelExperiment(props: ExperimentProps) {
  const [attempt, setAttempt] = useState(0)
  const archive = useRequest<{ items: ArchivedAnalysis[] }>(`/api/parallel/evidence?stage=${props.algorithm.stage}`, attempt)
  return <ParallelExperiment {...props} archive={{ ...archive, retry: () => setAttempt((value) => value + 1) }} />
}

type ArchiveRequest = ReturnType<typeof useRequest<{ items: ArchivedAnalysis[] }>> & { retry: () => void }

function ParallelExperiment({ algorithm, tradeId, setTradeId, archive }: ExperimentProps & { archive?: ArchiveRequest }) {
  const [run, setRun] = useState<{ data: CpuAnalysis; metrics: Metrics | null } | null>(null)
  const [failure, setFailure] = useState<{ message: string; metrics: Metrics | null } | null>(null)
  const [busy, setBusy] = useState(false)
  const active = useRef<AbortController | null>(null)
  const archiveSelectId = useId()
  const evidence = /^[+-]?\d+$/.test(tradeId)
    ? archive?.data?.items.find((item) => item.tradeId === Number(tradeId))
    : undefined

  useEffect(() => () => active.current?.abort(), [])

  function changeTradeId(value: string) {
    setTradeId(value)
    setRun(null)
    setFailure(null)
  }

  async function execute() {
    if (active.current) return
    const controller = new AbortController()
    active.current = controller
    setBusy(true)
    setRun(null)
    setFailure(null)
    const query = new URLSearchParams({ stage: String(algorithm.stage), tradeId })
    try {
      const answer = await request<CpuAnalysis>(`/api/parallel?${query}`, { signal: controller.signal })
      if (!controller.signal.aborted) setRun({ data: answer.data, metrics: answer.metrics })
    } catch (error) {
      if (!controller.signal.aborted) {
        setFailure({ message: errorMessage(error), metrics: error instanceof ApiRequestError ? error.metrics : null })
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
    void execute()
  }

  const cpu = (
    <section className="panel" aria-label="本机 CPU" aria-busy={busy}>
      <PanelTitle title="本机 CPU" actions={<Status tone="good">实时执行</Status>} />
      {busy && <Loading>正在读取逐笔成交并执行第 {algorithm.stage} 关…</Loading>}
      {failure && (
        <>
          <Failure message={failure.message} retry={() => void execute()} />
          {failure.metrics && <p className="trading-execution-error">本次进程总耗时 {milliseconds(failure.metrics.durationMs)}</p>}
        </>
      )}
      {!busy && !failure && !run && <Empty>运行本机 CPU 后查看计算结果和耗时。</Empty>}
      {run && <CpuResults run={run} algorithm={algorithm} />}
    </section>
  )

  return (
    <>
      <section className="panel">
        <PanelTitle title="交易查询" />
        <form className="trading-form" onSubmit={submit}>
          <div className="trading-fields">
            <label className="field">
              交易编号
              <input type="text" inputMode="numeric" required autoComplete="off" spellCheck={false} disabled={busy}
                value={tradeId} onChange={(event) => changeTradeId(event.target.value)} />
            </label>
            {archive && <div className="field">
              <label htmlFor={archiveSelectId}>实机归档样例</label>
              <Select id={archiveSelectId} value={evidence ? String(evidence.tradeId) : ''} disabled={busy || !archive.data?.items.length}
                onChange={(event) => { if (event.target.value) changeTradeId(event.target.value) }}>
                <option value="">选择已有样例</option>
                {archive.data?.items.map((item) => (
                  <option key={item.tradeId} value={item.tradeId}>{item.tradeId} · {caseNames[item.case] ?? item.case}</option>
                ))}
              </Select>
            </div>}
          </div>
          <button type="submit" className="button button-primary" disabled={busy}>
            <Play size={17} aria-hidden="true" />{busy ? '运行中…' : '运行本机 CPU'}
          </button>
        </form>
      </section>

      {archive ? <div className="parallel-results">
        {cpu}
        <section className="panel" aria-label="昇腾 NPU 实机归档">
          <PanelTitle title="昇腾 NPU" actions={<Status>实机验收归档</Status>} />
          {archive.loading && <Loading>正在读取实机归档…</Loading>}
          {archive.error && <Failure message={archive.error} retry={archive.retry} />}
          {archive.data && !evidence && <Empty>{archive.data.items.length ? '可从样例列表选择已归档交易。' : '此分支未附带实机归档。'}</Empty>}
          {evidence && <NpuResults evidence={evidence} algorithm={algorithm} local={run?.data.result ?? null} />}
        </section>
      </div> : cpu}
    </>
  )
}

function microseconds(value: number) {
  return `${formatNumber(value)} µs`
}

function milliseconds(value: number) {
  return `${formatNumber(value)} ms`
}

function TradeSummary({ result }: { result: TradeResult }) {
  return (
    <>
      <dl className="parallel-values">
        <div><dt>累计成交量（股）</dt><dd>{formatDecimalText(result.volumeShares)}</dd></div>
        <div><dt>累计成交额（USD）</dt><dd>{formatDecimalText(result.turnoverUsd)}</dd></div>
        <div><dt>VWAP（USD / 股）</dt><dd>{formatDecimalText(result.vwapUsd)}</dd></div>
      </dl>
      <dl className="parallel-facts">
        <div><dt>前缀成交笔数</dt><dd>{formatCount(result.prefixTrades)}</dd></div>
        {result.paddedLeaves !== null && (
          <>
            <div><dt>同日输入笔数</dt><dd>{formatCount(result.inputTrades)}</dd></div>
            <div><dt>补齐叶子</dt><dd>{formatCount(result.paddedLeaves)}</dd></div>
          </>
        )}
      </dl>
    </>
  )
}

function TimingRow({ label, children }: { label: string; children: ReactNode }) {
  return <div><dt>{label}</dt><dd>{children}</dd></div>
}

function CpuResults({ run, algorithm }: { run: { data: CpuAnalysis; metrics: Metrics | null }; algorithm: Algorithm }) {
  const { data, metrics } = run
  const { result, timings } = data
  return (
    <div className="parallel-body">
      <div className="parallel-outcome">
        <code className="stock-code">#{data.tradeId}</code>
        <div role="status"><Status tone={result?.decision === '投资成功' ? 'good' : result ? 'bad' : 'warning'}>{result?.decision ?? '查找失败'}</Status></div>
      </div>
      {result ? <TradeSummary result={result} /> : <p className="parallel-note">课程逐笔成交中没有该交易编号。</p>}
      <h3>本次耗时</h3>
      <dl className="parallel-timings">
        {metrics && <TimingRow label="进程总耗时">{milliseconds(metrics.durationMs)}</TimingRow>}
        <TimingRow label="读取数据">{microseconds(timings.readUs)}</TimingRow>
        <TimingRow label="查找和筛选">{microseconds(timings.filterUs)}</TimingRow>
        {timings.computeAverageUs !== null && <TimingRow label={algorithm.cpuTiming}>{microseconds(timings.computeAverageUs)}</TimingRow>}
        {timings.serialAverageUs !== null && <TimingRow label="CPU 串行参考均值">{microseconds(timings.serialAverageUs)}</TimingRow>}
      </dl>
      {result && <p className="parallel-note">计算均值来自预热 {timings.warmup} 次、正式运行 {timings.repeat} 次。</p>}
    </div>
  )
}

function NpuResults({ evidence, algorithm, local }: { evidence: ArchivedAnalysis; algorithm: Algorithm; local: TradeResult | null }) {
  const { result, source, timings, cores } = evidence
  const differs = local && (local.volumeShares !== result.volumeShares || local.turnoverUsd !== result.turnoverUsd ||
    local.vwapUsd !== result.vwapUsd || local.decision !== result.decision)
  return (
    <div className="parallel-body">
      <div className="parallel-outcome">
        <div className="actions"><code className="stock-code">#{evidence.tradeId}</code><span>{caseNames[evidence.case] ?? evidence.case}</span></div>
        <Status tone={result.decision === '投资成功' ? 'good' : 'bad'}>{result.decision}</Status>
      </div>
      <TradeSummary result={result} />
      {differs && <p className="parallel-note">该编号的本机结果与实机归档快照有差异。</p>}
      <h3>实机归档耗时</h3>
      <dl className="parallel-timings">
        <TimingRow label="提交至同步均值">{microseconds(timings.kernelWallAverageUs)}</TimingRow>
        <TimingRow label="实机进程总耗时">{milliseconds(timings.processUs / 1000)}</TimingRow>
        {timings.profileKernelUs !== null && <TimingRow label="设备 Kernel 剖析合计">{microseconds(timings.profileKernelUs)}</TimingRow>}
        <TimingRow label={algorithm.stage === 15 ? '启动 / 有数据 AIV' : '请求 / 单层最多 AIV'}>
          {algorithm.stage === 15 ? `${cores.used} / ${cores.active}` : `${cores.requested} / ${cores.used}`}
        </TimingRow>
      </dl>
      <p className="parallel-note">预热 {timings.warmup} 次，正式运行 {timings.repeat} 次。</p>
      <div className="parallel-source">
        <h3>归档来源</h3>
        <p>{source.environment} · 课程原始逐笔成交</p>
        <dl>
          <div><dt>设备结果</dt><dd><code>{source.deviceCsv}</code></dd></div>
          <div><dt>计时记录</dt><dd><code>{source.benchmarkCsv}</code></dd></div>
        </dl>
      </div>
    </div>
  )
}
