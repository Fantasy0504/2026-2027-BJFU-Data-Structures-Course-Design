import type { MouseEvent, ReactNode } from 'react'
import { appUrl } from './deployment'

export type Navigate = (path: string) => void
export type Theme = 'light' | 'dark'

export const sourcePath = '/source'
export const visualizationPath = '/visualization'

export function sourceRoute(stage: number, file?: string) {
  const params = new URLSearchParams({ stage: String(stage) })
  if (file !== undefined) params.set('file', file)
  return `${sourcePath}?${params}`
}

export function visualizationRoute(stage: number) {
  return `${visualizationPath}?stage=${stage}`
}

export function Link({ to, go, children, className, label, current }: {
  to: string
  go: Navigate
  children: ReactNode
  className?: string
  label?: string
  current?: 'page'
}) {
  function navigate(event: MouseEvent<HTMLAnchorElement>) {
    if (event.defaultPrevented || event.button !== 0 || event.metaKey || event.ctrlKey || event.altKey || event.shiftKey) return
    event.preventDefault()
    go(to)
  }

  return <a href={appUrl(to)} onClick={navigate} className={className} aria-label={label} aria-current={current}>{children}</a>
}
