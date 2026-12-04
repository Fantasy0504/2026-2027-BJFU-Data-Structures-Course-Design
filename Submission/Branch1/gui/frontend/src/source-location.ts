export interface SourceReference {
  path?: string
  anchor: string
  lines?: number
}

export interface SourceRange {
  start: number
  end: number
}

export function resolveSourceRange(text: string, { anchor, lines = 1 }: SourceReference): SourceRange | undefined {
  const source = text.split(/\r\n?|\n/)
  if (source.at(-1) === '') source.pop()
  const stripped = source.map((line) => line.trim())
  const index = stripped.indexOf(anchor)
  if (index < 0 || stripped.lastIndexOf(anchor) !== index || lines < 1 || index + lines > source.length) return
  return { start: index + 1, end: index + lines }
}
