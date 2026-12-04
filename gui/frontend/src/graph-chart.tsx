import { GraphChart as GraphSeries } from 'echarts/charts'
import type { GraphSeriesOption } from 'echarts/charts'
import { TooltipComponent } from 'echarts/components'
import type { TooltipComponentOption } from 'echarts/components'
import { init, use } from 'echarts/core'
import type { ComposeOption } from 'echarts/core'
import { CanvasRenderer } from 'echarts/renderers'
import { useEffect, useRef } from 'react'
import type { GraphArc, GraphVertex } from './api'
import { chartStyle } from './chart-style'
import type { Theme } from './navigation'

use([GraphSeries, TooltipComponent, CanvasRenderer])

const id = (vertex: GraphVertex) => String(vertex.id)

export default function GraphChart({ center, arcs, select, theme }: {
  center: GraphVertex
  arcs: GraphArc[]
  select: (vertex: GraphVertex) => void
  theme: Theme
}) {
  const element = useRef<HTMLDivElement>(null)

  useEffect(() => {
    const node = element.current
    if (!node) return
    const neighbors = new Map<string, GraphVertex>()
    for (const { to } of arcs) {
      if (to.id !== center.id) neighbors.set(id(to), to)
    }
    const { background, foreground, accent, textStyle, tooltip } = chartStyle(node)
    const chart = init(node, undefined, { renderer: 'canvas' })

    function render() {
      const width = chart.getWidth()
      const compact = width < 515
      const left = Math.floor(width * (compact ? .31 : .24))
      const right = Math.floor(width * (compact ? .33 : .27))
      const verticalInset = 32
      const availableHeight = chart.getHeight() - verticalInset * 2
      const columnOffset = (width - left - right) / 2
      const labelWidth = Math.min(128, left - 20)
      const label = {
        show: true, color: foreground, fontSize: 12, width: labelWidth,
        overflow: 'truncate', align: 'left',
      } as const
      const data: GraphSeriesOption['data'] = [{
        id: id(center), name: center.name, value: center.type, x: 0, y: 0,
        symbol: 'rect', symbolSize: 24, itemStyle: { color: accent },
        emphasis: { itemStyle: { color: accent } },
        label: {
          ...label, position: 'bottom', offset: [-12, 0], fontWeight: 700, distance: 8,
          textBorderColor: background, textBorderWidth: 3,
        },
      }]
      const rows = Math.ceil(neighbors.size / 2)
      const spacing = Math.min(72, availableHeight / Math.max(rows - 1, 1))
      for (const [index, vertex] of [...neighbors.values()].entries()) {
        const side = index % 2 === 0 ? 1 : -1
        const countOnSide = side === 1 ? rows : Math.floor(neighbors.size / 2)
        const labelSide = side === 1 ? 'right' : 'left'
        const labelOffset = side === 1 ? 0 : -labelWidth
        const stock = vertex.type === '股票简称'
        const itemStyle = stock ? { color: foreground } : { color: background, borderColor: foreground, borderWidth: 1.5 }
        data.push({
          id: id(vertex), name: vertex.name, value: vertex.type,
          symbol: stock ? 'circle' : 'diamond', symbolSize: stock ? 14 : 17,
          x: side * columnOffset, y: (Math.floor(index / 2) - (countOnSide - 1) / 2) * spacing,
          itemStyle, emphasis: { itemStyle },
          label: { ...label, position: labelSide, offset: [labelOffset, 0], distance: 6 },
        })
      }
      const occurrences = new Map<number, number>()
      const links = arcs.map(({ from, to, relation }) => {
        const repeat = occurrences.get(to.id) ?? 0
        occurrences.set(to.id, repeat + 1)
        const curveness = Math.min(.42, .14 * Math.ceil(repeat / 2)) * (repeat % 2 ? 1 : -1)
        return {
          source: id(from), target: id(to), name: relation.name,
          lineStyle: { curveness },
        }
      })
      chart.setOption<ComposeOption<GraphSeriesOption | TooltipComponentOption>>({
        animation: false,
        textStyle,
        tooltip: {
          ...tooltip,
          trigger: 'item',
          formatter: (event) => {
            if (Array.isArray(event)) return ''
            const edge = event.data as { source?: string; target?: string; name?: string }
            if (event.dataType === 'edge' && edge.target) {
              return `${center.name} · ${edge.name}\n${neighbors.get(edge.target)?.name ?? center.name}`
            }
            return `${event.name}\n${event.value ?? ''}`
          },
        },
        series: [{
          type: 'graph', layout: 'none', preserveAspect: true,
          left, right, top: verticalInset, bottom: verticalInset,
          data, links, lineStyle: { color: foreground, width: 1, opacity: 1 },
          emphasis: { focus: 'adjacency', lineStyle: { color: accent, width: 2, opacity: 1 } },
          blur: { lineStyle: { opacity: 1 }, itemStyle: { opacity: 1 }, label: { opacity: 1 } },
          edgeLabel: {
            show: arcs.length <= 3 && !compact,
            align: 'left', color: foreground, fontSize: 11, formatter: '{b}',
          },
        }],
      })
    }

    render()
    chart.on('click', (event) => {
      if (event.dataType !== 'node') return
      const target = (event.data as { id?: string }).id
      const vertex = target !== undefined ? neighbors.get(target) : undefined
      if (vertex) select(vertex)
    })
    const observer = new ResizeObserver(() => {
      if (node.clientWidth !== chart.getWidth() || node.clientHeight !== chart.getHeight()) {
        chart.resize()
        render()
      }
    })
    observer.observe(node)
    return () => {
      observer.disconnect()
      chart.dispose()
    }
  }, [arcs, center, select, theme])

  return (
    <figure className="graph-figure" aria-label={`${center.name}的邻接关系图`}>
      <div className="graph-canvas" ref={element} aria-hidden="true" />
      <figcaption>
        <ul>
          <li><span className="graph-swatch graph-swatch-center" />中心实体</li>
          <li><span className="graph-swatch graph-swatch-stock" />相邻股票</li>
          <li><span className="graph-swatch graph-swatch-attribute" />其他相邻实体</li>
        </ul>
        <span>点选节点可展开，完整关系见明细。</span>
      </figcaption>
    </figure>
  )
}
