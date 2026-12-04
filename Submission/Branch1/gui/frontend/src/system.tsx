import { ArrowRight } from 'lucide-react'
import { useState } from 'react'
import type { ReactNode } from 'react'
import { formatCount, useRequest } from './api'
import type { DataFile, Module, SystemInfo } from './api'
import { publicDemo } from './deployment'
import { graphAlgorithms, graphRoute } from './knowledge-graph'
import { Link, sourceRoute, visualizationRoute } from './navigation'
import type { Navigate } from './navigation'
import { parallelAlgorithms } from './parallel'
import { searchAlgorithms } from './search-lab'
import { tradingAlgorithms } from './trading'
import { Empty, Failure, fileStatus, Loading, PageTitle, PanelTitle, Status } from './ui'

const entries = {
  1: { title: '按位置查询', to: '/stocks?view=position', hint: '从 1 开始检索顺序表' },
  2: { title: '删除股票', to: '/stocks', hint: '在股票详情中执行删除' },
  3: { title: '修改公司全称', to: '/stocks', hint: '在股票详情中更新公司名称' },
  21: { title: 'AI 智能问答', to: '/ai', hint: '依据课程图谱回答' },
}

function useSystem() {
  const [attempt, setAttempt] = useState(0)
  const info = useRequest<SystemInfo>('/api/system/info', attempt)
  const modules = useRequest<{ items: Module[] }>('/api/system/modules', attempt)
  return { info, modules, retry: () => setAttempt((value) => value + 1) }
}

function Metric({ title, value, children }: { title: string; value: number | null | undefined; children: ReactNode }) {
  return (
    <article className="metric panel">
      <h2>{title}</h2>
      <p className="metric-value tabular-nums">{formatCount(value)}</p>
      <p className="metric-caption">{children}</p>
    </article>
  )
}

function FileList({ files, details }: { files: DataFile[]; details?: boolean }) {
  if (!files.length) return <Empty>没有可显示的数据路径</Empty>
  return (
    <ul className={`file-list${details ? ' file-list-detailed' : ''}`}>
      {files.map((file) => (
        <li key={file.id}>
          <div className="file-name"><strong>{file.label}</strong>{details && <code>{file.path}</code>}</div>
          {fileStatus[file.status]}
        </li>
      ))}
    </ul>
  )
}

function ModuleList({ modules, go }: { modules: Module[]; go?: Navigate }) {
  if (!modules.length) return <Empty>当前没有已接入的模块</Empty>
  return (
    <ul className="module-list">
      {modules.map((module) => {
        const fullModeOnly = publicDemo && (module.stage === 2 || module.stage === 3 || module.stage === 21)
        const entry = entries[module.stage as keyof typeof entries]
        const search = searchAlgorithms.find(({ stage }) => stage === module.stage)
        const trading = tradingAlgorithms.find(({ stage }) => stage === module.stage)
        const parallel = parallelAlgorithms.find(({ stage }) => stage === module.stage)
        const graph = graphAlgorithms.find(({ stage }) => stage === module.stage)
        const title = entry?.title ?? search?.title ?? trading?.title ?? parallel?.title ?? graph?.title ?? module.name
        const to = entry?.to ?? (search && `/stocks/search-lab?stage=${search.stage}`)
          ?? (trading && `/trading?stage=${trading.stage}`) ?? (parallel && `/parallel?stage=${parallel.stage}`)
          ?? (graph && graphRoute(graph.stage))
        return (
          <li key={module.stage}>
            <div className="module-name"><strong>{title}</strong><small>第 {module.stage} 关{go && !fullModeOnly && entry?.hint ? ` · ${entry.hint}` : ''}</small></div>
            <div className="actions">
              {go && <Link to={visualizationRoute(module.stage)} go={go} className="text-link" label={`查看第 ${module.stage} 关可视化`}>可视化</Link>}
              {go && <Link to={sourceRoute(module.stage)} go={go} className="text-link" label={`查看第 ${module.stage} 关源码`}>源码</Link>}
              {fullModeOnly ? <Status>仅完整模式</Status> : go && to && module.status === 'connected'
                ? <Link to={to} go={go} className="text-link" label={`打开${title}`}>打开<ArrowRight size={14} aria-hidden="true" /></Link>
                : <Status tone={module.status === 'connected' ? 'good' : 'warning'}>{module.status === 'connected' ? '已接入' : '执行文件不可用'}</Status>}
            </div>
          </li>
        )
      })}
    </ul>
  )
}

export function Overview({ go }: { go: Navigate }) {
  const { info, modules, retry } = useSystem()
  const summary = info.data?.summary
  return (
    <>
      <div className="overview-hero">
        <PageTitle title="系统总览">股票信息管理与智能分析系统</PageTitle>
        <Link to="/stocks" go={go} className="overview-link">
          进入股票管理<ArrowRight size={64} strokeWidth={1.25} aria-hidden="true" />
        </Link>
      </div>

      {info.error && <Failure message={info.error} retry={retry} />}
      {info.loading && <Loading>正在读取系统数据…</Loading>}
      {!info.loading && (
        <div className="metrics">
          <Metric title="股票数量" value={summary?.stockCount}>{publicDemo ? '合成股票档案' : '当前工作数据'}</Metric>
          <Metric title="历史行情记录" value={summary?.historyCount}>{publicDemo ? '合成日行情' : '课程日行情文件'}</Metric>
          <Metric title="Web 已接入算法" value={summary?.webModuleCount}>课程算法已完成 {formatCount(summary?.completedStageCount)} 关</Metric>
        </div>
      )}

      <div className="overview-columns">
        <section className="panel">
          <PanelTitle title="已接入算法" />
          {modules.loading && <Loading />}
          {modules.error && <Failure message={modules.error} retry={retry} />}
          {modules.data && <ModuleList modules={modules.data.items.filter(({ status }) => status === 'connected')} go={go} />}
        </section>
        <section className="panel">
          <PanelTitle title="数据文件状态" actions={<Link className="text-link" to="/system" go={go}>{publicDemo ? '查看详情' : '查看路径'}<ArrowRight size={14} aria-hidden="true" /></Link>} />
          {info.loading && <Loading />}
          {info.error && <Failure message={info.error} retry={retry} />}
          {info.data && <FileList files={info.data.dataFiles} />}
        </section>
      </div>
    </>
  )
}

export function SystemPage() {
  const { info, modules, retry } = useSystem()
  const environment = info.data?.environment
  return (
    <>
      <PageTitle title="系统信息">{publicDemo ? '演示数据状态、构建环境与接入模块' : '后端构建环境、课程数据路径与接入模块'}</PageTitle>
      {info.loading && <Loading>正在读取系统信息…</Loading>}
      {info.error && <Failure message={info.error} retry={retry} />}
      {info.data && environment && (
        <>
          <section className="panel system-identity">
            <div><h2>{info.data.name}</h2><p>{info.data.englishName}</p></div>
            <Status tone={info.data.status === 'ok' ? 'good' : 'warning'}>{info.data.status === 'ok' ? '后端运行正常' : '后端状态异常'}</Status>
          </section>
          <div className="system-columns">
            <section className="panel">
              <PanelTitle title="构建环境" />
              <dl className="environment-list">
                <div><dt>平台</dt><dd>{environment.platform}</dd></div>
                <div><dt>CPU 架构</dt><dd>{environment.architecture}</dd></div>
                <div><dt>编译器</dt><dd>{environment.compiler}</dd></div>
                <div><dt>C++ 标准</dt><dd>{environment.cppStandard}</dd></div>
                <div><dt>构建类型</dt><dd>{environment.buildType || '默认'}</dd></div>
              </dl>
            </section>
            <section className="panel">
              <PanelTitle title="技术架构" />
              <ul className="stack-list">{info.data.architecture.map((technology) => <li key={technology}>{technology}</li>)}</ul>
            </section>
          </div>
          <section className="panel">
            <PanelTitle title={publicDemo ? '数据文件状态' : '数据路径'}>
              {!publicDemo && '原始行情与知识图谱保留课程快照。股票维护写入独立工作目录。'}
            </PanelTitle>
            <FileList files={info.data.dataFiles} details={!publicDemo} />
          </section>
        </>
      )}
      <section className="panel">
        <PanelTitle title="当前 Web 模块" />
        {modules.loading && <Loading />}
        {modules.error && <Failure message={modules.error} retry={retry} />}
        {modules.data && <ModuleList modules={modules.data.items} />}
      </section>
    </>
  )
}
