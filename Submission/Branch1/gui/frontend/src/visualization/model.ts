import type { SourceReference } from '../source-location'

export type Mark = 'current' | 'result' | 'muted'

export interface Cell {
  value: string
  note?: string
  mark?: Mark
}

export interface Row {
  label: string
  cells: Cell[]
  compact?: boolean
  linked?: boolean
}

export interface Volume {
  label: string
  value: number
}

export interface PlotNode extends Cell {
  id: string
  x: number
  y: number
}

export interface PlotEdge {
  from: string
  to: string
  label?: string
  mark?: Mark
}

export interface Diagram {
  kind: 'diagram'
  label: string
  width: number
  height: number
  nodes: PlotNode[]
  edges: PlotEdge[]
}

export type Scene = Diagram
  | { kind: 'rows'; rows: Row[] }
  | { kind: 'bars'; label: string; max: number; bars: { value: number | null; label: string; mark?: Mark }[] }

export interface Step {
  title: string
  description: string
  scene: Scene
  source: SourceReference
}

export interface Trace {
  input: string
  steps: Step[]
}

export function createTrace(input: string) {
  const steps: Step[] = []
  return {
    input,
    steps,
    add(title: string, description: string, scene: Scene, source: string | SourceReference) {
      steps.push({ title, description, scene, source: typeof source === 'string' ? { anchor: source } : source })
    },
  }
}

export function row(label: string, cells: Cell[]): Scene {
  return { kind: 'rows', rows: [{ label, cells }] }
}

export function cell(value: string, note?: string, mark?: Mark): Cell {
  return { value, note, mark }
}

export function bars(label: string, values: (Volume | null)[], max: number, mark: (index: number) => Mark | undefined): Scene {
  return {
    kind: 'bars', label, max,
    bars: values.map((entry, index) => ({
      label: entry?.label ?? '空位', value: entry?.value ?? null, mark: mark(index),
    })),
  }
}

export interface TreeNode extends Cell {
  id: string
  children: TreeNode[]
}

export function treeDiagram(label: string, root: TreeNode): Diagram {
  const nodes: PlotNode[] = []
  const edges: PlotEdge[] = []
  let leaf = 0
  let depth = 0

  function place(node: TreeNode, level: number): number {
    depth = Math.max(depth, level)
    const positions = node.children.map((child) => {
      edges.push({ from: node.id, to: child.id, mark: child.mark === 'current' ? 'current' : undefined })
      return place(child, level + 1)
    })
    const x = positions.length ? (positions[0] + positions[positions.length - 1]) / 2 : leaf++
    const { id, value, note, mark } = node
    nodes.push({ id, value, note, mark, x, y: 38 + level * 64 })
    return x
  }

  place(root, 0)
  const width = Math.max(382, leaf * 100 + 16)
  for (const node of nodes) {
    node.x = leaf === 1 ? width / 2 : 53 + node.x * (width - 106) / (leaf - 1)
  }
  return { kind: 'diagram', label, width, height: 76 + depth * 64, nodes, edges }
}
