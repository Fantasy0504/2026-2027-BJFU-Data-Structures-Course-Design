import { ArrowUpRight, ChevronLeft, ChevronRight, CodeXml, LocateFixed, Pause, Play, RotateCcw } from 'lucide-react'
import { useEffect, useMemo, useState } from 'react'
import { CourseFiles, loadCourseFile } from './course-source'
import type { Course } from './course-source'
import { courseSources } from './course-sources'
import { Link, sourceRoute, visualizationRoute } from './navigation'
import type { Navigate } from './navigation'
import { Failure, PageTitle, Select } from './ui'
import type { Cell, Diagram, Scene, Trace } from './visualization/model'
import { traces } from './visualization/traces'
import './visualization.css'

const groups = [
  { label: '股票档案', from: 1, to: 3 },
  { label: '查找结构', from: 4, to: 10 },
  { label: '成交量排序', from: 11, to: 14 },
  { label: '并行计算', from: 15, to: 16 },
  { label: '知识图谱与问答', from: 17, to: 21 },
]

export default function VisualizationPage({ stage, go }: { stage: string | null; go: Navigate }) {
  const course = courseSources.find((candidate) => String(candidate.stage) === stage) ?? courseSources[0]
  const trace = useMemo(() => traces[course.stage]?.(), [course.stage])

  return (
    <>
      <PageTitle title="算法可视化">用内置小型样例逐步观察数据结构的变化、关键比较和输出结果。</PageTitle>
      <section className="panel visualization" aria-label="算法演示">
        <div className="visualization-toolbar">
          <label className="field">课程关卡
            <Select value={course.stage} onChange={(event) => go(visualizationRoute(Number(event.target.value)))}>
              {groups.map(({ label, from, to }) => (
                <optgroup label={label} key={from}>
                  {courseSources.filter((candidate) => candidate.stage >= from && candidate.stage <= to).map((candidate) => (
                    <option key={candidate.stage} value={candidate.stage}>第 {candidate.stage} 关 · {candidate.title}</option>
                  ))}
                </optgroup>
              ))}
            </Select>
          </label>
          <Link to={sourceRoute(course.stage)} go={go} className="button"><CodeXml size={17} aria-hidden="true" />查看对应源码<ArrowUpRight size={14} aria-hidden="true" /></Link>
        </div>
        {trace ? <Player key={course.stage} course={course} trace={trace} /> : <Failure message="当前关卡暂未提供演示。" />}
      </section>
    </>
  )
}

function Player({ course, trace }: { course: Course; trace: Trace }) {
  const [index, setIndex] = useState(0)
  const [playing, setPlaying] = useState(false)
  const [browsedPath, setBrowsedPath] = useState<string | null>(null)
  const last = trace.steps.length - 1
  const frame = trace.steps[index]
  const currentPath = frame.source.path ?? course.entry?.path ?? null

  useEffect(() => {
    if (course.files.length < 2) return
    const paths = new Set(trace.steps.map(({ source }) => source.path ?? course.entry?.path))
    for (const file of course.files) {
      if (paths.has(file.path)) void loadCourseFile(file).catch(() => {})
    }
  }, [course, trace])

  useEffect(() => {
    if (!playing || index >= last) return
    const timer = window.setTimeout(() => {
      setIndex(index + 1)
      if (index + 1 === last) setPlaying(false)
    }, 850)
    return () => window.clearTimeout(timer)
  }, [index, last, playing])

  function move(next: number) {
    setPlaying(false)
    setBrowsedPath(null)
    setIndex(next)
  }

  function toggle() {
    setBrowsedPath(null)
    if (!playing && index === last) setIndex(0)
    setPlaying(!playing)
  }

  function chooseFile(path: string) {
    setPlaying(false)
    setBrowsedPath(path === currentPath ? null : path)
  }

  return (
    <>
      <div className="visualization-input"><strong>演示样例</strong><p>{trace.input}</p></div>
      <div className="visualization-layout">
        <div className="visualization-demo">
          <div className="visualization-board">
            <div className="visualization-scene"><SceneView scene={frame.scene} /></div>
            <ul className="visualization-legend" aria-label="图例">
              <li><i data-mark="current" aria-hidden="true" />当前操作</li>
              <li><i data-mark="result" aria-hidden="true" />已确定</li>
              <li><i data-mark="muted" aria-hidden="true" />已排除</li>
            </ul>
          </div>
          <div className="visualization-player">
            <p className="visualization-count">第 <strong>{index + 1}</strong> / {trace.steps.length} 步</p>
            <div className="visualization-step" aria-live={playing ? 'off' : 'polite'} aria-atomic="true">
              <h2>{frame.title}</h2>
              <p>{frame.description}</p>
            </div>
            <div className="actions visualization-transport" role="group" aria-label="播放控制">
              <button className="icon-button" type="button" aria-label="从头开始" title="从头开始" disabled={index === 0 && !playing && !browsedPath} onClick={() => move(0)}><RotateCcw size={17} aria-hidden="true" /></button>
              <button className="icon-button" type="button" aria-label="上一步" title="上一步" disabled={index === 0} onClick={() => move(index - 1)}><ChevronLeft size={20} aria-hidden="true" /></button>
              <button className="button button-primary" type="button" onClick={toggle}>
                {playing ? <Pause size={16} aria-hidden="true" /> : <Play size={16} aria-hidden="true" />}{playing ? '暂停' : '播放'}
              </button>
              <button className="icon-button" type="button" aria-label="下一步" title="下一步" disabled={index === last} onClick={() => move(index + 1)}><ChevronRight size={20} aria-hidden="true" /></button>
            </div>
            <label className="visualization-progress">步骤进度
              <input type="range" min={1} max={trace.steps.length} value={index + 1} aria-valuetext={`第 ${index + 1} 步，${frame.title}`} onChange={(event) => move(Number(event.target.value) - 1)} />
            </label>
          </div>
        </div>
        <section className="visualization-source" aria-labelledby="visualization-source-title">
          <header className="visualization-source-heading">
            <h2 id="visualization-source-title">完整源码</h2>
            {browsedPath && <button className="button button-small" type="button" onClick={() => setBrowsedPath(null)}><LocateFixed size={16} aria-hidden="true" />定位当前步骤</button>}
          </header>
          <CourseFiles course={course} path={browsedPath ?? currentPath} choose={chooseFile}
            focus={browsedPath ? undefined : { reference: frame.source, step: index }} />
        </section>
      </div>
    </>
  )
}

function CellText({ value, note, mark }: Cell) {
  const state = mark && ({ current: '当前操作', result: '已确定', muted: '已排除' })[mark]
  return <><strong>{value}</strong>{note && <small>{note}</small>}{state && <span className="sr-only">{state}</span>}</>
}

function SceneView({ scene }: { scene: Scene }) {
  if (scene.kind === 'diagram') return <Network scene={scene} />
  if (scene.kind === 'bars') {
    return (
      <div className="visualization-chart">
        <h3>{scene.label}</h3>
        <ol className="visualization-bars" aria-label={scene.label} tabIndex={0}>
          {scene.bars.map(({ label, value, mark }, index) => (
            <li key={index} data-mark={mark}>
              <div className="visualization-bar-track" aria-hidden="true">
                {value !== null && <span style={{ height: `${100 * value / scene.max}%` }} />}
              </div>
              <CellText value={value === null ? '—' : String(value)} note={label} mark={mark} />
            </li>
          ))}
        </ol>
      </div>
    )
  }
  return (
    <div className="visualization-rows">
      {scene.rows.map(({ label, cells, compact, linked }, index) => (
        <div key={index}>
          <h3>{label}</h3>
          <ol className="visualization-cells" data-compact={compact || undefined} data-linked={linked || undefined} aria-label={label} tabIndex={linked ? 0 : undefined}>
            {cells.map((item, position) => (
              <li data-mark={item.mark} key={position}><CellText {...item} /></li>
            ))}
          </ol>
        </div>
      ))}
    </div>
  )
}

function Network({ scene }: { scene: Diagram }) {
  const nodes = new Map(scene.nodes.map((node) => [node.id, node]))
  const activeEdges = scene.edges.filter((edge) => edge.label)
  const percent = (value: number, limit: number) => `${100 * value / limit}%`
  return (
    <div className="visualization-chart">
      <h3>{scene.label}</h3>
      <div className="visualization-network-scroll" role="region" aria-label={scene.label} tabIndex={0}>
        <div className="visualization-network" style={{ aspectRatio: `${scene.width} / ${scene.height}`, minWidth: Math.round(scene.width * .75) }}>
          {scene.edges.map((edge, index) => {
            const from = nodes.get(edge.from)!
            const to = nodes.get(edge.to)!
            const dx = to.x - from.x
            const dy = to.y - from.y
            return (
              <span className="visualization-edge" key={index} data-mark={edge.mark} aria-hidden="true" style={{
                left: percent(from.x, scene.width), top: percent(from.y, scene.height), width: percent(Math.hypot(dx, dy), scene.width),
                transform: `rotate(${Math.atan2(dy, dx)}rad)`,
              }} />
            )
          })}
          {scene.nodes.map((node) => (
            <div className="visualization-node" key={node.id} data-mark={node.mark} style={{ left: percent(node.x, scene.width), top: percent(node.y, scene.height) }}><CellText {...node} /></div>
          ))}
        </div>
      </div>
      {activeEdges.length > 0 && (
        <ul className="visualization-relationships" aria-label="当前关系">
          {activeEdges.map((edge, index) => (
            <li key={index}>{nodes.get(edge.from)!.value}　→　{edge.label}　→　{nodes.get(edge.to)!.value}</li>
          ))}
        </ul>
      )}
    </div>
  )
}
