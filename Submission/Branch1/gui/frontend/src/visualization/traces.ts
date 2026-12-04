import { graphTraces } from './graph'
import type { Trace } from './model'
import { parallelTraces } from './parallel'
import { searchTraces } from './search'
import { sortingTraces } from './sorting'

export const traces: Partial<Record<number, () => Trace>> = { ...searchTraces, ...sortingTraces, ...parallelTraces, ...graphTraces }
