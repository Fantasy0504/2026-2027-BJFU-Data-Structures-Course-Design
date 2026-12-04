import { useLayoutEffect, useMemo, useRef } from 'react'
import type { ClipboardEvent, KeyboardEvent, ReactNode } from 'react'
import bash from 'refractor/bash'
import cmake from 'refractor/cmake'
import { refractor } from 'refractor/core'
import cpp from 'refractor/cpp'
import type { SourceRange } from './source-location'

refractor.register(bash)
refractor.register(cmake)
refractor.register(cpp)

type Token = ReturnType<typeof refractor.highlight>['children'][number]

function sourceLanguage(path: string) {
  if (path.endsWith('.sh')) return 'bash'
  if (path.endsWith('CMakeLists.txt')) return 'cmake'
  return 'cpp'
}

function renderToken(token: Token, index: number): ReactNode {
  if (token.type === 'text') return token.value
  if (token.type !== 'element') return null
  const classes = token.properties.className
  return <span key={index} className={Array.isArray(classes) ? classes.join(' ') : undefined}>{token.children.map(renderToken)}</span>
}

export default function SourceCode({ path, text, range, step }: { path: string; text: string; range?: SourceRange; step?: number }) {
  const viewport = useRef<HTMLDivElement>(null)
  const activeLines = useRef<HTMLSpanElement>(null)
  const code = useRef<HTMLElement>(null)
  const language = sourceLanguage(path)
  const highlighted = useMemo(() => refractor.highlight(text, language).children.map(renderToken), [language, text])
  const lineCount = text.split(/\r\n?|\n/).length - Number(/[\r\n]$/.test(text))
  const start = range?.start
  const end = range?.end

  useLayoutEffect(() => {
    const pane = viewport.current
    const active = activeLines.current
    if (!pane || !active) return
    const top = active.getBoundingClientRect().top - pane.getBoundingClientRect().top + pane.scrollTop
    const inset = Math.min(pane.clientHeight / 4, Math.max(0, (pane.clientHeight - active.offsetHeight) / 2))
    pane.scrollTop = top - inset
    pane.scrollLeft = 0
  }, [start, end, step])

  function selectAllCode(event: KeyboardEvent<HTMLDivElement>) {
    if (!(event.metaKey || event.ctrlKey) || event.altKey || event.shiftKey || event.key.toLowerCase() !== 'a') return
    const selection = window.getSelection()
    if (!selection || !code.current) return
    selection.selectAllChildren(code.current)
    event.preventDefault()
  }

  function copySelection(event: ClipboardEvent<HTMLDivElement>) {
    const selection = window.getSelection()
    if (!selection || selection.isCollapsed) return
    const ranges = Array.from({ length: selection.rangeCount }, (_, index) => selection.getRangeAt(index))
    if (ranges.some((range) => !event.currentTarget.contains(range.commonAncestorContainer))) return
    // DOM ranges preserve the original whitespace, including the final newline.
    event.clipboardData.setData('text/plain', ranges.map((range) => range.toString()).join(''))
    event.preventDefault()
  }

  return (
    <div ref={viewport} className="source-code" tabIndex={0} role="region" aria-label="完整源代码" onKeyDown={selectAllCode} onCopy={copySelection}>
      <div className="source-code-layout">
        {range && <span ref={activeLines} className="source-active-range" aria-hidden="true" style={{
          top: `calc(var(--source-padding) + ${range.start - 1} * var(--source-line-height))`,
          height: `calc(${range.end - range.start + 1} * var(--source-line-height))`,
        }} />}
        <div className="source-line-numbers" aria-hidden="true">
          {Array.from({ length: lineCount }, (_, index) => (
            <span key={index} data-line={index + 1} data-highlighted={range && index + 1 >= range.start && index + 1 <= range.end ? true : undefined} />
          ))}
        </div>
        <pre><code ref={code} className={`language-${language}`}>{highlighted}</code></pre>
      </div>
    </div>
  )
}
