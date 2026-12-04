import { BarChart, CandlestickChart } from 'echarts/charts'
import { AxisPointerComponent, DataZoomComponent, GridComponent, TooltipComponent } from 'echarts/components'
import { init, use } from 'echarts/core'
import { CanvasRenderer } from 'echarts/renderers'
import { useEffect, useRef } from 'react'
import { formatNumber } from './api'
import type { HistoryPoint } from './api'
import { chartStyle } from './chart-style'
import type { Theme } from './navigation'

use([BarChart, CandlestickChart, GridComponent, TooltipComponent, AxisPointerComponent, DataZoomComponent, CanvasRenderer])

export default function HistoryChart({ points, theme }: { points: HistoryPoint[]; theme: Theme }) {
  const chartNode = useRef<HTMLDivElement>(null)

  useEffect(() => {
    const element = chartNode.current
    if (!element) return

    const rows = [...points].sort((first, second) => first.date.localeCompare(second.date))
    const dates = rows.map((row) => row.date)
    const prices = rows.map(({ open, close, low, high }) => [open, close, low, high])
    const { background, foreground, accent, textStyle, tooltip } = chartStyle(element)
    const volume = rows.map(({ volume, open, close }) => {
      const color = close >= open ? accent : foreground
      return { value: volume, itemStyle: { color }, emphasis: { itemStyle: { color } } }
    })
    const chart = init(element, undefined, { renderer: 'canvas' })
    const axis = {
      axisLine: { lineStyle: { color: foreground } },
      axisLabel: { align: 'left', color: foreground, fontSize: 11 },
      axisTick: { show: false },
    } as const
    const valueLabel = { ...axis.axisLabel, align: 'right', margin: 8 } as const
    const candle = { color: accent, color0: background, borderColor: accent, borderColor0: foreground }
    chart.setOption({
      animation: false,
      textStyle,
      tooltip: {
        ...tooltip,
        trigger: 'axis',
        axisPointer: { type: 'cross', crossStyle: { color: foreground } },
        formatter: (items: { dataIndex: number }[]) => {
          const row = rows[items[0]?.dataIndex]
          if (!row) return ''
          return [row.date, `开盘价 ${formatNumber(row.open)}`, `收盘价 ${formatNumber(row.close)}`,
            `最高价 ${formatNumber(row.high)}`, `最低价 ${formatNumber(row.low)}`, `成交量 ${formatNumber(row.volume)}`].join('\n')
        },
      },
      axisPointer: {
        link: [{ xAxisIndex: [0, 1] }],
        lineStyle: { color: foreground },
        label: { backgroundColor: foreground, color: background },
      },
      grid: [{ left: 52, right: 16, top: 16, height: '50%' }, { left: 52, right: 16, top: '62%', height: '15%' }],
      xAxis: [
        { ...axis, type: 'category', data: dates, axisLabel: { show: false }, boundaryGap: true },
        { ...axis, type: 'category', data: dates, gridIndex: 1, boundaryGap: true, axisLabel: { ...axis.axisLabel, hideOverlap: true, showMaxLabel: false } },
      ],
      yAxis: [
        { ...axis, type: 'value', scale: true, axisLabel: valueLabel, splitLine: { lineStyle: { color: foreground, width: .5 } } },
        { ...axis, type: 'value', gridIndex: 1, splitNumber: 2, splitLine: { show: false }, axisLabel: { ...valueLabel, formatter: compactVolume } },
      ],
      dataZoom: [
        { type: 'inside', xAxisIndex: [0, 1], zoomOnMouseWheel: 'ctrl', moveOnMouseWheel: false },
        {
          type: 'slider', xAxisIndex: [0, 1], bottom: 8, height: 18,
          borderColor: foreground, backgroundColor: background, fillerColor: 'transparent',
          dataBackground: { lineStyle: { color: foreground }, areaStyle: { opacity: 0 } },
          selectedDataBackground: { lineStyle: { color: accent }, areaStyle: { opacity: 0 } },
          handleIcon: 'path://M0 0H5V16H0Z', handleStyle: { color: accent, borderColor: accent },
          moveHandleIcon: 'path://M0 0H16V3H0Z', moveHandleStyle: { color: foreground, opacity: 1 },
          brushStyle: { color: accent, opacity: 1 },
          emphasis: { handleStyle: { color: foreground, borderColor: foreground }, moveHandleStyle: { color: accent, opacity: 1 } },
          textStyle,
        },
      ],
      series: [
        { type: 'candlestick', name: 'K 线', data: prices, itemStyle: candle, emphasis: { itemStyle: candle } },
        { type: 'bar', name: '成交量', data: volume, xAxisIndex: 1, yAxisIndex: 1 },
      ],
    })

    const observer = new ResizeObserver(() => chart.resize())
    observer.observe(element)
    return () => {
      observer.disconnect()
      chart.dispose()
    }
  }, [points, theme])

  return (
    <figure className="chart-figure" aria-label="股票 K 线与成交量图">
      <figcaption><span><span className="price-swatch price-swatch-up" />上涨</span><span><span className="price-swatch price-swatch-down" />下跌</span><span>下方为成交量</span></figcaption>
      <div className="history-chart" ref={chartNode} aria-hidden="true" />
    </figure>
  )
}

function compactVolume(value: number) {
  if (value >= 100_000_000) return `${Number((value / 100_000_000).toPrecision(2))}亿`
  if (value >= 10_000) return `${Number((value / 10_000).toPrecision(2))}万`
  return String(value)
}
