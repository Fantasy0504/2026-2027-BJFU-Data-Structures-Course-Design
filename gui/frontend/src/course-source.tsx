import { ArrowUpRight, ChevronDown, CodeXml, Copy } from 'lucide-react'
import { lazy, Suspense, useEffect, useState } from 'react'
import type { ReactNode } from 'react'
import { courseSources } from './course-sources'
import type { CourseFile } from './course-sources'
import { Link, sourceRoute, visualizationRoute } from './navigation'
import type { Navigate } from './navigation'
import { resolveSourceRange } from './source-location'
import type { SourceReference } from './source-location'
import { Failure, Loading, PageTitle, PanelTitle, Select } from './ui'

export type Course = (typeof courseSources)[number]
interface SourceFocus {
  reference: SourceReference
  step: number
}

const SourceCode = lazy(() => import('./source-code'))
const sourceCache = new Map<string, string | Promise<string>>()

export function loadCourseFile(file: CourseFile): Promise<string> {
  const cached = sourceCache.get(file.url)
  if (cached !== undefined) return Promise.resolve(cached)
  const request = fetch(file.url).then((response) => {
    if (!response.ok || response.headers.get('content-type')?.includes('text/html')) throw new Error('Invalid source response')
    return response.text()
  }).then((text) => {
    sourceCache.set(file.url, text)
    return text
  }, (error: unknown) => {
    sourceCache.delete(file.url)
    throw error
  })
  sourceCache.set(file.url, request)
  return request
}

export function CourseSource({ stage, path, go }: { stage: string | null; path: string | null; go: Navigate }) {
  const course = courseSources.find((candidate) => String(candidate.stage) === stage) ?? courseSources[0]

  return (
    <>
      <PageTitle title="关卡源码" actions={<Link to={visualizationRoute(course.stage)} go={go} className="button">查看算法可视化<ArrowUpRight size={16} aria-hidden="true" /></Link>}>查看课程第 1～21 关的完整实现。</PageTitle>
      <section className="panel" aria-label="源码浏览">
        <CourseFiles course={course} path={path} choose={(file) => go(sourceRoute(course.stage, file))} controls={
          <label className="field">课程关卡
            <Select value={course.stage} onChange={(event) => go(sourceRoute(Number(event.target.value)))}>
              {courseSources.map((candidate) => (
                <option key={candidate.stage} value={candidate.stage}>第 {candidate.stage} 关 · {candidate.title}</option>
              ))}
            </Select>
          </label>
        } />
      </section>
    </>
  )
}

export function StageSource({ stage }: { stage: number }) {
  const course = courseSources.find((candidate) => candidate.stage === stage)
  const [activated, setActivated] = useState(false)
  const [path, setPath] = useState<string | null>(null)
  if (!course) return null

  return (
    <details className="source-disclosure" onToggle={(event) => {
      if (event.currentTarget.open) setActivated(true)
    }}>
      <summary>
        <CodeXml size={18} aria-hidden="true" />
        <span>第 {stage} 关完整源码 · {course.title}</span>
        <ChevronDown size={18} aria-hidden="true" />
      </summary>
      {activated && <CourseFiles course={course} path={path} choose={setPath} />}
    </details>
  )
}

export function CourseFiles({ course, path, choose, controls, focus }: {
  course: Course
  path: string | null
  choose: (path: string) => void
  controls?: ReactNode
  focus?: SourceFocus
}) {
  const file = course.files.find((candidate) => candidate.path === path) ?? course.entry
  const showFiles = file && course.files.length > 1

  return (
    <>
      {(controls || showFiles) && (
        <div className="source-controls">
          {controls}
          {showFiles && (
            <label className="field">源码文件
              <Select value={file.path} onChange={(event) => choose(event.target.value)}>
                {course.files.map((candidate) => <option key={candidate.path} value={candidate.path}>{candidate.path}</option>)}
              </Select>
            </label>
          )}
        </div>
      )}
      {file ? <SourceFile key={file.repositoryPath} file={file} focus={focus} /> : <Failure message="当前关卡的源码文件不可用。" />}
    </>
  )
}

type SourceState = { status: 'loading' } | { status: 'ready'; text: string } | { status: 'error' }

function SourceFile({ file, focus }: { file: CourseFile; focus?: SourceFocus }) {
  const [state, setState] = useState<SourceState>(() => {
    const cached = sourceCache.get(file.url)
    return typeof cached === 'string' ? { status: 'ready', text: cached } : { status: 'loading' }
  })
  const [attempt, setAttempt] = useState(0)
  const [copyMessage, setCopyMessage] = useState('')
  const githubPath = file.repositoryPath.split('/').map(encodeURIComponent).join('/')
  const range = focus && state.status === 'ready' ? resolveSourceRange(state.text, focus.reference) : undefined

  useEffect(() => {
    let active = true
    void loadCourseFile(file).then((text) => {
      if (active) setState((previous) => previous.status === 'ready' ? previous : { status: 'ready', text })
    }, () => {
      if (active) setState({ status: 'error' })
    })
    return () => { active = false }
  }, [file, attempt])

  async function copy() {
    if (state.status !== 'ready') return
    try {
      await navigator.clipboard.writeText(state.text)
      setCopyMessage('已复制')
    } catch {
      setCopyMessage('请选中代码手动复制。')
    }
  }

  return (
    <>
      <PanelTitle title={file.path} actions={
        <>
          <span role="status">{copyMessage}</span>
          <button type="button" className="button button-small" onClick={() => void copy()} disabled={state.status !== 'ready'}><Copy size={16} aria-hidden="true" />复制代码</button>
          <a className="button button-small" href={`https://github.com/Fantasy0504/------/blob/codex/sanitized-stock-analysis/${githubPath}`} target="_blank" rel="noreferrer">在 GitHub 查看<ArrowUpRight size={16} aria-hidden="true" /></a>
        </>
      }>
        {focus && state.status === 'ready' && (range
          ? `当前步骤 · 第 ${range.start === range.end ? range.start : `${range.start}–${range.end}`} 行`
          : '当前步骤的源码位置不可用。')}
      </PanelTitle>
      {state.status === 'loading' && <Loading>正在读取源码…</Loading>}
      {state.status === 'error' && <Failure message="源码加载失败。" retry={() => {
        setState({ status: 'loading' })
        setAttempt((value) => value + 1)
      }} />}
      {state.status === 'ready' && (
        <Suspense fallback={<Loading>正在显示源码…</Loading>}>
          <SourceCode path={file.path} text={state.text} range={range} step={focus?.step} />
        </Suspense>
      )}
    </>
  )
}
