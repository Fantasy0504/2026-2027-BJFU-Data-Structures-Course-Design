import { ArrowUpRight, Clock3, Send } from 'lucide-react'
import { useEffect, useRef, useState } from 'react'
import type { FormEvent } from 'react'
import { ApiRequestError, errorMessage, formatCount, request, useRequest } from './api'
import type { Metrics } from './api'
import { StageSource } from './course-source'
import { publicDemo } from './deployment'
import { Link } from './navigation'
import type { Navigate } from './navigation'
import { Empty, Failure, Loading, PageTitle, Pagination, PanelTitle, Status } from './ui'

interface QaStatus {
  configuration: 'ready' | 'invalid' | 'missing'
  graphReady: boolean
  algorithmReady: boolean
}

interface Evidence {
  id: string
  head: string
  relation: string
  tail: string
  tailType: string
}

interface SearchResult {
  id: string
  stockCount: number
  stocks: { name: string; evidenceIds: string[] }[]
}

interface QaData {
  mode: 'model' | 'fallback' | 'no-content'
  text: string
  sentences: { text: string; citationId: string }[]
  warning: { code: string; message: string } | null
  evidence: Evidence[]
  result: SearchResult | null
  timings: {
    retrievalMs: number | null
    modelCalls: { phase: 'analysis' | 'generation'; attempt: number; durationMs: number }[]
  }
}

type Run =
  | { status: 'pending'; question: string }
  | { status: 'error'; question: string; message: string; metrics: Metrics | null }
  | { status: 'ready'; question: string; data: QaData; metrics: Metrics | null }

const examples = [
  '样例星桥的上市交易所和主营业务是什么？',
  '知识图谱收录了多少支股票？',
  '有哪些股票与样例星桥位于同一城市？',
]
const qaModes = {
  model: { label: '模型生成', tone: 'good' },
  fallback: { label: '图谱保底', tone: 'warning' },
  'no-content': { label: '无相关内容', tone: 'neutral' },
} as const
const evidencePageSize = 8
const ms = new Intl.NumberFormat('zh-CN', { maximumFractionDigits: 3 })

function unavailableReason(status: QaStatus) {
  if (!status.algorithmReady) return '第 21 关问答执行文件不可用，请重新构建后端。'
  if (!status.graphReady) return '课程图谱文件缺失或无法读取，请检查原始实体及关系文件。'
  if (status.configuration === 'missing') return '后端缺少 DeepSeek 配置。配置地址、密钥与模型后，请重启本地服务。'
  if (status.configuration === 'invalid') return '后端无法读取有效的 DeepSeek 配置，请检查设置后重启本地服务。'
  return null
}

export function StockQa({ go }: { go: Navigate }) {
  if (!publicDemo) return <QaWorkspace go={go} />
  return (
    <>
      <PageTitle title="AI 智能问答">模型问答仅在受保护的工作台中启用。演示可查询知识图谱和相关推荐。</PageTitle>
      <StageSource stage={21} />
      <Link to="/knowledge-graph" go={go} className="button back-link">打开知识图谱<ArrowUpRight size={14} aria-hidden="true" /></Link>
    </>
  )
}

function QaWorkspace({ go }: { go: Navigate }) {
  const [draft, setDraft] = useState('')
  const [run, setRun] = useState<Run | null>(null)
  const [statusVersion, setStatusVersion] = useState(0)
  const [evidencePage, setEvidencePage] = useState(1)
  const [citation, setCitation] = useState<{ id: string } | null>(null)
  const active = useRef<AbortController | null>(null)
  const prompt = useRef<HTMLTextAreaElement>(null)
  const status = useRequest<QaStatus>('/api/qa/status', statusVersion)
  const unavailable = status.data ? unavailableReason(status.data) : null
  const ready = Boolean(status.data && !unavailable)
  const answer = run?.status === 'ready' ? run.data : null
  const metrics = run && 'metrics' in run ? run.metrics : null
  const bytes = new TextEncoder().encode(draft).length
  const overLimit = bytes > 4096
  const busy = run?.status === 'pending'

  useEffect(() => () => active.current?.abort(), [])

  useEffect(() => {
    if (!citation) return
    const row = document.getElementById(`qa-citation-${citation.id}`)
    row?.focus({ preventScroll: true })
    row?.scrollIntoView({ block: 'nearest' })
  }, [citation])

  async function ask(question: string) {
    if (!ready || active.current) return
    const controller = new AbortController()
    active.current = controller
    setRun({ status: 'pending', question })
    setEvidencePage(1)
    setCitation(null)
    try {
      const result = await request<QaData>('/api/qa', {
        method: 'POST', signal: controller.signal, headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ question }),
      })
      if (!controller.signal.aborted) setRun({ status: 'ready', question, data: result.data, metrics: result.metrics })
    } catch (error) {
      if (!controller.signal.aborted) {
        setRun({ status: 'error', question, message: errorMessage(error), metrics: error instanceof ApiRequestError ? error.metrics : null })
      }
    } finally {
      if (active.current === controller) active.current = null
    }
  }

  function submit(event: FormEvent<HTMLFormElement>) {
    event.preventDefault()
    if (draft.trim() && !overLimit) void ask(draft)
  }

  function showCitation(id: string) {
    const index = answer?.evidence.findIndex((entry) => entry.id === id) ?? -1
    if (index >= 0) setEvidencePage(Math.floor(index / evidencePageSize) + 1)
    setCitation({ id })
  }

  return (
    <>
      <PageTitle title="AI 智能问答" actions={status.loading ? <Status>正在检查配置</Status> :
        <Status tone={ready ? 'good' : 'warning'}>{ready ? '后端配置已载入' : '问答服务不可用'}</Status>}>
        使用 DeepSeek 和课程原始股票知识图谱，查询股票属性、筛选结果与相似股票。
      </PageTitle>
      {status.error && <Failure message={status.error} retry={() => setStatusVersion((version) => version + 1)} />}
      {unavailable && <Failure message={unavailable} retry={() => setStatusVersion((version) => version + 1)} />}
      <div className="qa-layout">
        <div className="qa-main">
          <section className="panel">
            <PanelTitle title="提问">
              第 21 关根据课程图谱独立处理每个问题。
            </PanelTitle>
            <form className="qa-form" onSubmit={submit}>
              <div className="field">
                <label htmlFor="qa-question">股票问题</label>
                <textarea id="qa-question" ref={prompt} rows={3} value={draft}
                  aria-describedby="qa-input-hint" aria-invalid={overLimit || undefined}
                  placeholder="问一支股票、一个行业或一组筛选条件"
                  onChange={(event) => setDraft(event.target.value)}
                  onKeyDown={(event) => {
                    if (event.key === 'Enter' && (event.metaKey || event.ctrlKey) && !event.nativeEvent.isComposing) {
                      event.preventDefault()
                      event.currentTarget.form?.requestSubmit()
                    }
                  }} />
              </div>
              <div className="qa-form-actions">
                <p id="qa-input-hint" className={overLimit ? 'qa-input-error' : undefined}>
                  单行输入 · {formatCount(bytes)} / 4,096 字节
                </p>
                <button className="button button-primary" type="submit" disabled={!ready || busy || !draft.trim() || overLimit}>
                  <Send size={16} aria-hidden="true" />{busy ? '正在回答' : '发送问题'}
                </button>
              </div>
              <div className="qa-examples">
                <strong>试着问</strong>
                {examples.map((example) => (
                  <button className="button button-small" key={example} type="button" onClick={() => {
                    setDraft(example)
                    prompt.current?.focus()
                  }}>{example}</button>
                ))}
              </div>
            </form>
            <StageSource stage={21} />
          </section>

          <section className="panel" aria-label="问答结果" aria-busy={busy}>
            <PanelTitle title="问答结果" actions={answer && <Status tone={qaModes[answer.mode].tone}>{qaModes[answer.mode].label}</Status>} />
            {!run && <Empty>提交问题后，这里会显示回答及引用。</Empty>}
            {run && <p className="qa-asked"><strong>问题</strong><span>{run.question}</span></p>}
            {run?.status === 'pending' && <Loading>正在执行课程问答程序…</Loading>}
            {run?.status === 'error' && (
              <Failure message={run.message} retry={() => void ask(run.question)} />
            )}
            {answer && (
              <div className="qa-answer" aria-live="polite">
                {answer.warning && <p className="qa-warning" role="status"><strong>答案生成失败，已使用图谱保底</strong><span>{answer.warning.message}</span></p>}
                {answer.sentences.length ? answer.sentences.map(({ text, citationId }) => (
                  <p className="qa-sentence" key={citationId}>
                    {text} <button className="qa-citation" type="button" onClick={() => showCitation(citationId)}
                      aria-label={`查看依据 ${citationId}`}>{citationId}</button>
                  </p>
                )) : <p>{answer.text}</p>}
              </div>
            )}
          </section>
        </div>

        <aside className="qa-aside" aria-label="回答依据与执行信息">
          <section className="panel" aria-label="图谱依据">
            <PanelTitle title="图谱依据" actions={<Link to="/knowledge-graph" go={go} className="button button-small">打开图谱<ArrowUpRight size={14} aria-hidden="true" /></Link>}>
              课程原始 <code>entity.txt</code> 与 <code>relation.txt</code>
            </PanelTitle>
            {answer?.result && <StockMatches result={answer.result} showCitation={showCitation} />}
            {answer && answer.evidence.length > 0 ? (
              <div className="qa-evidence">
                <ul aria-label="证据三元组">
                  {answer.evidence.slice((evidencePage - 1) * evidencePageSize, evidencePage * evidencePageSize).map((entry) => (
                    <li key={entry.id} id={`qa-citation-${entry.id}`} tabIndex={-1}
                      className={citation?.id === entry.id ? 'qa-evidence-selected' : undefined}>
                      <div><span className="qa-evidence-id">{entry.id}</span><strong>{entry.head}</strong></div>
                      <p><span>{entry.relation}</span><span aria-hidden="true"> → </span>{entry.tail}</p>
                      <small>{entry.tailType}</small>
                    </li>
                  ))}
                </ul>
                {answer.evidence.length > evidencePageSize && (
                  <Pagination page={evidencePage} size={evidencePageSize} total={answer.evidence.length}
                    change={setEvidencePage} label="图谱证据分页" />
                )}
              </div>
            ) : !answer?.result && <Empty>{answer ? '本次未返回图谱证据。' : '回答中的引用会链接到这里。'}</Empty>}
          </section>
          <section className="panel" aria-label="执行耗时">
            <PanelTitle title="执行耗时" actions={<Clock3 size={18} aria-hidden="true" />} />
            {!metrics ? <Empty>运行后显示实测耗时。</Empty> : (
              <dl className="qa-timings">
                <div><dt>问答进程</dt><dd>{ms.format(metrics.durationMs)} ms</dd></div>
                {answer?.timings.modelCalls.map(({ phase, attempt, durationMs }) => (
                  <div key={`${phase}-${attempt}`}>
                    <dt>{phase === 'analysis' ? '语义分析' : '答案生成'}{attempt > 1 && ` · 第 ${attempt} 次`}</dt>
                    <dd>{ms.format(durationMs)} ms</dd>
                  </div>
                ))}
                {answer?.timings.retrievalMs != null && <div><dt>图谱检索</dt><dd>{ms.format(answer.timings.retrievalMs)} ms</dd></div>}
              </dl>
            )}
          </section>
        </aside>
      </div>
    </>
  )
}

function StockMatches({ result, showCitation }: { result: SearchResult; showCitation: (id: string) => void }) {
  const [page, setPage] = useState(1)
  const size = 10
  return (
    <section className="qa-matches" id="qa-citation-R1" tabIndex={-1} aria-label="股票检索结果">
      <p><span className="qa-evidence-id">{result.id}</span><strong>共 {formatCount(result.stockCount)} 支股票</strong></p>
      <details>
        <summary>查看匹配股票及其依据</summary>
        <ul aria-label="匹配股票">
          {result.stocks.slice((page - 1) * size, page * size).map(({ name, evidenceIds }, index) => (
            <li key={`${page}-${index}`}>
              <span>{name}</span>
              {evidenceIds.map((id, reference) => (
                <button type="button" className="qa-citation" key={`${id}-${reference}`} onClick={() => showCitation(id)}
                  aria-label={`查看依据 ${id}`}>{id}</button>
              ))}
            </li>
          ))}
        </ul>
        {result.stockCount > size && <Pagination page={page} size={size} total={result.stockCount}
          change={setPage} label="匹配股票分页" />}
      </details>
    </section>
  )
}
