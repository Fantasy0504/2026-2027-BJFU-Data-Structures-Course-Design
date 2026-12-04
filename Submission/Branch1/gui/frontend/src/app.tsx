import { ArrowLeft, Menu, Moon, Sun, X } from 'lucide-react'
import { lazy, Suspense, useCallback, useEffect, useLayoutEffect, useRef, useState } from 'react'
import type { KeyboardEvent } from 'react'
import { useRequest } from './api'
import { CourseSource } from './course-source'
import { appPathname, appUrl, publicDemo } from './deployment'
import { KnowledgeGraph } from './knowledge-graph'
import { Link, sourcePath, visualizationPath } from './navigation'
import type { Theme } from './navigation'
import { ParallelAnalysis } from './parallel'
import { StockQa } from './qa'
import { SearchLab } from './search-lab'
import { Overview, SystemPage } from './system'
import { StockWorkspace } from './stocks'
import { TradingStatistics } from './trading'
import { Loading, PageTitle, Status } from './ui'

const VisualizationPage = lazy(() => import('./visualization-page'))

const pages = [
  { path: '/', label: '系统总览' },
  { path: '/stocks', label: '股票信息管理' },
  { path: '/stocks/search-lab', label: '股票查找实验室' },
  { path: '/trading', label: '股票交易统计' },
  { path: '/parallel', label: '并行计算分析' },
  { path: '/knowledge-graph', label: '股票知识图谱' },
  { path: '/ai', label: 'AI 智能问答' },
  { path: visualizationPath, label: '算法可视化' },
  { path: sourcePath, label: '关卡源码' },
  { path: '/system', label: '系统信息' },
]

function currentLocation() {
  return `${appPathname(window.location.pathname)}${window.location.search}`
}

function initialTheme(): Theme {
  try {
    const preference = localStorage.getItem('stock-analytics-theme')
    if (preference === 'dark' || preference === 'light') return preference
  } catch {
    // The system preference also works when the browser restricts storage.
  }
  return window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'
}

export function App() {
  const [location, setLocation] = useState(() => ({ url: currentLocation() }))
  const activeLocation = useRef(location)
  const [theme, setTheme] = useState(initialTheme)
  const [drawer, setDrawer] = useState(false)
  const health = useRequest<{ status: string }>('/api/health')
  const main = useRef<HTMLElement>(null)
  const menuButton = useRef<HTMLButtonElement>(null)
  const closeButton = useRef<HTMLButtonElement>(null)
  const previousRoute = useRef(appPathname(window.location.pathname))

  const closeDrawer = useCallback(() => {
    setDrawer(false)
    requestAnimationFrame(() => menuButton.current?.focus({ preventScroll: true }))
  }, [])

  useEffect(() => {
    function restoreLocation() {
      const url = currentLocation()
      if (url !== activeLocation.current.url) {
        activeLocation.current = { url }
        setLocation(activeLocation.current)
      }
      setDrawer(false)
    }
    window.addEventListener('popstate', restoreLocation)
    return () => window.removeEventListener('popstate', restoreLocation)
  }, [])

  useLayoutEffect(() => {
    document.documentElement.dataset.theme = theme
    try {
      localStorage.setItem('stock-analytics-theme', theme)
    } catch {
      // Keep the active session theme when the browser restricts storage.
    }
  }, [theme])

  useEffect(() => {
    if (!drawer) return
    closeButton.current?.focus()
    function handleResize() {
      if (!menuButton.current?.getClientRects().length) setDrawer(false)
    }
    window.addEventListener('resize', handleResize)
    return () => window.removeEventListener('resize', handleResize)
  }, [drawer])

  function handleDrawerKey(event: KeyboardEvent<HTMLElement>) {
    if (event.key === 'Escape') {
      event.preventDefault()
      closeDrawer()
    }
    if (event.key !== 'Tab') return
    const first = closeButton.current
    const last = event.currentTarget.querySelector<HTMLAnchorElement>('.main-nav a:last-child')
    const from = event.shiftKey ? first : last
    const to = event.shiftKey ? last : first
    if (document.activeElement === from && to) {
      event.preventDefault()
      to.focus()
    }
  }

  function go(path: string) {
    // Responses still in flight must not navigate after the user has left their page.
    if (location !== activeLocation.current) return
    if (path !== location.url) {
      window.history.pushState(null, '', appUrl(path))
      activeLocation.current = { url: path }
      setLocation(activeLocation.current)
      window.scrollTo(0, 0)
      if (drawer && path.split('?')[0] === previousRoute.current) closeDrawer()
      else setDrawer(false)
    } else if (drawer) {
      closeDrawer()
    }
  }

  const [path, query = ''] = location.url.split('?')
  const params = new URLSearchParams(query)
  const staticPage = pages.find((candidate) => candidate.path === path)
  const stockCode = staticPage ? undefined : /^\/stocks\/([a-z0-9_-]+)$/i.exec(path)?.[1]
  const page = staticPage || (stockCode ? pages[1] : undefined)
  const healthy = health.data?.status === 'ok'
  const serviceName = publicDemo ? '演示服务' : '本地服务'
  const toggleName = theme === 'dark' ? '切换浅色主题' : '切换深色主题'
  const ThemeIcon = theme === 'dark' ? Sun : Moon

  useEffect(() => {
    document.title = page ? `${page.label} · Stock Analytics` : '页面未找到 · Stock Analytics'
    if (previousRoute.current !== path) {
      previousRoute.current = path
      main.current?.focus({ preventScroll: true })
    }
  }, [page, path])

  return (
    <div className="app-shell">
      <a className="skip-link" href="#main" inert={drawer}>跳转到主内容</a>
      <header className="topbar" inert={drawer}>
        <Link to="/" go={go} className="brand" label="Stock Analytics 首页">Stock Analytics</Link>
        <div className="topbar-actions">
          {health.loading ? <Status>正在连接</Status> : <Status tone={healthy ? 'good' : 'bad'}>{serviceName}{healthy ? '在线' : '离线'}</Status>}
          <button type="button" className="icon-button theme-button" aria-label={toggleName} title={toggleName} onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')}><ThemeIcon size={19} aria-hidden="true" /></button>
          <button ref={menuButton} type="button" className="menu-button icon-button" aria-label="打开导航菜单" aria-expanded={drawer} aria-controls="main-navigation" onClick={() => setDrawer(true)}><Menu size={20} aria-hidden="true" /></button>
        </div>
      </header>

      {drawer && <div className="drawer-backdrop" aria-hidden="true" onClick={closeDrawer} />}
      <aside id="main-navigation" className={`sidebar${drawer ? ' sidebar-open' : ''}`}
        role={drawer ? 'dialog' : undefined} aria-modal={drawer || undefined} aria-label={drawer ? '主导航菜单' : undefined}
        onKeyDown={drawer ? handleDrawerKey : undefined}>
        <button ref={closeButton} type="button" className="drawer-close icon-button" aria-label="关闭导航菜单" onClick={closeDrawer}><X size={20} aria-hidden="true" /></button>
        <nav className="main-nav" aria-label="主导航">
          {pages.map(({ path, label }) => (
            <Link key={path} to={path} go={go} className="nav-link" current={page?.path === path ? 'page' : undefined}>{label}</Link>
          ))}
        </nav>
        <div className="sidebar-footer">
          <strong>Stock Analytics</strong>
          <span>数据结构课程设计</span>
        </div>
      </aside>

      <main className="main" id="main" tabIndex={-1} ref={main} inert={drawer}>
        <p className="demo-notice">股票档案、行情和知识图谱使用合成样例</p>
        {path === '/' && <Overview go={go} />}
        {(path === '/stocks' || stockCode) && <StockWorkspace code={stockCode} openPosition={params.get('view') === 'position'} go={go} theme={theme} />}
        {path === '/stocks/search-lab' && <SearchLab stage={params.get('stage')} go={go} />}
        {path === '/trading' && <TradingStatistics stage={params.get('stage')} go={go} />}
        {path === '/parallel' && <ParallelAnalysis stage={params.get('stage')} go={go} />}
        {path === '/knowledge-graph' && <KnowledgeGraph stage={params.get('stage')} entity={params.get('entity')} go={go} theme={theme} />}
        {path === '/ai' && <StockQa go={go} />}
        {path === visualizationPath && <Suspense fallback={<Loading>正在读取演示…</Loading>}><VisualizationPage stage={params.get('stage')} go={go} /></Suspense>}
        {path === sourcePath && <CourseSource stage={params.get('stage')} path={params.get('file')} go={go} />}
        {path === '/system' && <SystemPage />}
        {!page && <><PageTitle title="页面未找到" /><Link to="/" go={go} className="button back-link"><ArrowLeft size={16} aria-hidden="true" />返回系统总览</Link></>}
      </main>
    </div>
  )
}
