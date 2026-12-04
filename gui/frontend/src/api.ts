import { useEffect, useState } from 'react'
import { appUrl, publicDemo } from './deployment'

export interface Metrics {
  stage: number
  exitCode: number
  durationMs: number
}

export interface Stock {
  position: number
  code: string
  shortName: string
  englishName: string
  companyName: string
  exchange: string
  industryCode: string
  industry: string
  subIndustry: string
  listingDate: string
  province: string
  city: string
  legalRepresentative: string
  address: string
  website: string
  email: string
  phone: string
  mainBusiness: string
  businessScope: string
}

export interface Filters {
  cities: string[]
  industries: string[]
  exchanges: string[]
}

interface Page<T> {
  items: T[]
  page: number
  pageSize: number
  total: number
}

export interface StockPage extends Page<Stock> {
  filters: Filters
}

export interface HistoryPoint {
  date: string
  open: number
  close: number
  high: number
  low: number
  volume: number
  turnover: number
  turnoverRate: string
  changePercent: string
  change: number
}

export interface HistoryPage extends Page<HistoryPoint> {
  code: string
}

export interface GraphVertex {
  id: number
  name: string
  type: string
}

interface GraphRelation {
  id: number
  name: string
}

export interface GraphArc {
  from: GraphVertex
  to: GraphVertex
  relation: GraphRelation
}

export interface GraphDirectory extends Page<GraphVertex> {
  query: string
  vertexCount: number
  relations: GraphRelation[]
}

export interface GraphNeighbors extends Page<GraphArc> {
  center: GraphVertex | null
  vertexCount: number
  directedArcCount: number
}

export interface GraphRecommendations extends Page<{
  stock: GraphVertex
  evidence: GraphArc[]
  attributes: GraphArc[]
}> {
  entity: GraphVertex | null
  nativeMessage: string | null
}

export interface DataFile {
  id: string
  label: string
  path: string
  status: 'ready' | 'missing' | 'invalid'
  count: number | null
}

export interface SystemInfo {
  name: string
  englishName: string
  status: string
  environment: {
    platform: string
    architecture: string
    compiler: string
    cppStandard: string
    buildType: string
  }
  summary: {
    stockCount: number | null
    historyCount: number | null
    webModuleCount: number
    completedStageCount: number
  }
  dataFiles: DataFile[]
  architecture: string[]
}

export interface Module {
  stage: number
  name: string
  status: string
}

interface ResponseBody<T> {
  success: boolean
  data: T
  error: { code: string; message: string } | null
  metrics: Metrics | null
}

export class ApiRequestError extends Error {
  constructor(message: string, readonly metrics: Metrics | null) {
    super(message)
  }
}

export async function request<T>(path: string, options?: RequestInit): Promise<ResponseBody<T>> {
  let response: Response
  try {
    response = await fetch(appUrl(path), options)
  } catch (error) {
    if (options?.signal?.aborted) throw error
    throw new Error(publicDemo ? '无法连接演示服务，请稍后重试。' : '无法连接本地服务，请检查后端是否正在运行。')
  }

  let result: ResponseBody<T>
  try {
    result = await response.json() as ResponseBody<T>
  } catch (error) {
    if (options?.signal?.aborted) throw error
    throw new Error(`服务返回了无法读取的响应（HTTP ${response.status}）。`)
  }
  if (!response.ok || result?.success !== true) {
    throw new ApiRequestError(result?.error?.message || `请求失败（HTTP ${response.status}）。`, result?.metrics ?? null)
  }
  return result
}

interface RequestState<T> {
  data: T | null
  error: string | null
  loading: boolean
}

const pending = { data: null, error: null, loading: true }

export function useRequest<T>(path: string, version = 0): RequestState<T> {
  const key = `${version}:${path}`
  const [state, setState] = useState<RequestState<T> & { key: string }>({ key, ...pending })

  useEffect(() => {
    const controller = new AbortController()
    setState({ key, ...pending })
    request<T>(path, { signal: controller.signal }).then(
      ({ data }) => {
        if (!controller.signal.aborted) setState({ key, data, error: null, loading: false })
      },
      (error: unknown) => {
        if (!controller.signal.aborted) setState({ key, data: null, error: errorMessage(error), loading: false })
      },
    )
    return () => controller.abort()
  }, [key, path])

  return state.key === key ? state : pending
}

export function errorMessage(error: unknown) {
  return error instanceof Error ? error.message : '请求失败，请稍后重试。'
}

const count = new Intl.NumberFormat('zh-CN')
const number = new Intl.NumberFormat('zh-CN', { maximumFractionDigits: 4 })

export function formatCount(value: number | null | undefined) {
  return value == null ? '—' : count.format(value)
}

export function formatNumber(value: number) {
  return number.format(value)
}

export function formatDecimalText(value: string) {
  const [integer, fraction] = value.split('.')
  const grouped = integer.replace(/\B(?=(\d{3})+(?!\d))/g, ',')
  return fraction === undefined ? grouped : `${grouped}.${fraction}`
}
