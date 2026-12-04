import { AlertCircle, ChevronDown, ChevronLeft, ChevronRight, Inbox, LoaderCircle } from 'lucide-react'
import { useLayoutEffect, useId, useRef } from 'react'
import type { ReactNode, SelectHTMLAttributes } from 'react'
import { formatCount } from './api'

export function Loading({ children = '正在加载…' }: { children?: ReactNode }) {
  return <div className="feedback" role="status"><LoaderCircle className="spin" size={21} aria-hidden="true" />{children}</div>
}

export function Failure({ message, retry }: { message: string; retry?: () => void }) {
  return (
    <div className="alert alert-error" role="alert">
      <AlertCircle size={18} aria-hidden="true" />
      <span>{message}</span>
      {retry && <button type="button" className="button button-small" onClick={retry}>重试</button>}
    </div>
  )
}

export function Empty({ children }: { children: ReactNode }) {
  return <div className="feedback"><Inbox size={24} aria-hidden="true" />{children}</div>
}

export function PageTitle({ title, children, actions }: { title: string; children?: ReactNode; actions?: ReactNode }) {
  return (
    <header className="page-title">
      <div><h1>{title}</h1>{children && <p>{children}</p>}</div>
      {actions && <div className="actions">{actions}</div>}
    </header>
  )
}

export function PanelTitle({ title, children, actions }: { title: string; children?: ReactNode; actions?: ReactNode }) {
  return (
    <header className="panel-heading">
      <div><h2>{title}</h2>{children && <p>{children}</p>}</div>
      {actions && <div className="actions">{actions}</div>}
    </header>
  )
}

export function Status({ tone = 'neutral', children }: { tone?: 'good' | 'bad' | 'warning' | 'neutral'; children: ReactNode }) {
  return <span className={`status status-${tone}`}><span aria-hidden="true" />{children}</span>
}

export const fileStatus = {
  ready: <Status tone="good">已就绪</Status>,
  missing: <Status tone="warning">缺失</Status>,
  invalid: <Status tone="bad">不可用</Status>,
}

export function Select({ children, ...props }: SelectHTMLAttributes<HTMLSelectElement>) {
  return (
    <span className="select-wrap">
      <select {...props}>{children}</select><ChevronDown size={16} aria-hidden="true" />
    </span>
  )
}

export function Pagination({ page, size, total, change, label = '分页', busy = false }: {
  page: number
  size: number
  total: number
  change: (page: number) => void
  label?: string
  busy?: boolean
}) {
  const pages = Math.max(1, Math.ceil(total / size))
  return (
    <nav className="pagination" aria-label={label}>
      <span>{total ? `${formatCount((page - 1) * size + 1)}–${formatCount(Math.min(page * size, total))} / 共 ${formatCount(total)} 条` : '共 0 条'}</span>
      <div className="actions">
        <button className="icon-button" type="button" aria-label="上一页" disabled={page <= 1} aria-disabled={busy || undefined} onClick={() => { if (!busy) change(page - 1) }}><ChevronLeft size={17} /></button>
        <span aria-current="page">{page} / {pages}</span>
        <button className="icon-button" type="button" aria-label="下一页" disabled={page >= pages} aria-disabled={busy || undefined} onClick={() => { if (!busy) change(page + 1) }}><ChevronRight size={17} /></button>
      </div>
    </nav>
  )
}

export function Dialog({ title, close, busy, children }: {
  title: string
  close: () => void
  busy: boolean
  children: ReactNode
}) {
  const dialog = useRef<HTMLDialogElement>(null)
  const titleId = useId()

  useLayoutEffect(() => {
    const element = dialog.current
    const previousFocus = document.activeElement
    element?.showModal()
    return () => {
      element?.close()
      if (previousFocus instanceof HTMLElement && previousFocus.isConnected) previousFocus.focus()
    }
  }, [])

  return (
    <dialog ref={dialog} className="dialog" aria-labelledby={titleId} onCancel={(event) => {
      event.preventDefault()
      if (!busy) close()
    }}>
      <h2 id={titleId}>{title}</h2>
      {children}
    </dialog>
  )
}
