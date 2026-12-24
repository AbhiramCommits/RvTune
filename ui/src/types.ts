// TypeScript types mirroring the rvtune JSON export schema (schema_version 1).
// See docs/json_schema.md for the authoritative description.

export interface CacheConfig {
  size: number;
  line_size: number;
  assoc: number;
  miss_penalty: number;
}

export interface PipelineConfig {
  mul_latency: number;
  mulh_latency?: number;
  div_by_zero_latency?: number;
  store_latency?: number;
  redirect_penalty?: number;
  memory_blocks?: number;
  muldiv_blocks?: number;
  div_latency: number;
  load_latency: number;
  mispredict_penalty: number;
  branch_predictor: { type: string; entries: number };
  icache: CacheConfig;
  dcache: CacheConfig;
}

export interface RunConfig {
  schema_version: number;
  pipeline: PipelineConfig;
}

export type StallReason =
  | 'load_use'
  | 'muldiv'
  | 'icache_miss'
  | 'dcache_miss'
  | 'branch_mispredict'
  | 'redirect'
  | 'memory_busy';

export type StallMap = Record<StallReason, number>;

export interface RunMetadata {
  tool: string;
  tool_version: string;
  elf: string;
  config: string;
  timestamp: string;
  entry: string;
  halt: string;
  exit_code: number;
}

export interface Aggregate {
  cycles: number;
  instructions: number;
  cpi: number;
  ipc: number;
  stalls: StallMap;
  stall_total: number;
  branches: number;
  mispredicts: number;
  mispredict_rate: number;
  icache: { accesses: number; misses: number; miss_rate: number };
  dcache: {
    accesses: number;
    misses: number;
    miss_rate: number;
    loads: number;
    stores: number;
    load_misses: number;
    store_misses: number;
  };
}

export interface FunctionRow {
  name: string;
  start: string;
  cycles: number;
  instructions: number;
  cpi: number;
  dominant_stall: StallReason;
  stalls: StallMap;
}

export interface BlockRow {
  pc: string;
  cycles: number;
  instructions: number;
  executions: number;
  dominant_stall: StallReason;
  stalls: StallMap;
}

export interface SourceRow {
  file: string;
  line: number;
  cycles: number;
  instructions: number;
}

export interface RunReport {
  schema_version: number;
  metadata: RunMetadata;
  config: RunConfig;
  aggregate: Aggregate;
  functions: FunctionRow[];
  basic_blocks: BlockRow[];
  source_lines?: SourceRow[];
}

export const STALL_REASONS: StallReason[] = [
  'load_use',
  'muldiv',
  'icache_miss',
  'dcache_miss',
  'branch_mispredict',
  'redirect',
  'memory_busy',
];

export const STALL_LABELS: Record<StallReason, string> = {
  load_use: 'load-use',
  muldiv: 'mul/div',
  icache_miss: 'I$ miss',
  dcache_miss: 'D$ miss',
  branch_mispredict: 'mispredict',
  redirect: 'taken branch/jump',
  memory_busy: 'memory busy',
};

export const STALL_COLORS: Record<StallReason, string> = {
  load_use: '#4f8cff',
  muldiv: '#ff9f43',
  icache_miss: '#9b5de5',
  dcache_miss: '#f15bb5',
  branch_mispredict: '#00bbf9',
  redirect: '#2ec4b6',
  memory_busy: '#c0ca33',
};

export function isRunReport(value: unknown): value is RunReport {
  if (typeof value !== 'object' || value === null) return false;
  const v = value as Record<string, unknown>;
  return (
    typeof v.schema_version === 'number' &&
    typeof v.aggregate === 'object' &&
    Array.isArray(v.functions) &&
    Array.isArray(v.basic_blocks)
  );
}
