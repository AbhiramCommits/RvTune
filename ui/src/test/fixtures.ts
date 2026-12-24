import type { FunctionRow, RunReport, StallMap, StallReason } from '../types';

export function makeStalls(partial: Partial<Record<StallReason, number>> = {}): StallMap {
  return {
    load_use: 0,
    muldiv: 0,
    icache_miss: 0,
    dcache_miss: 0,
    branch_mispredict: 0,
    redirect: 0,
    memory_busy: 0,
    ...partial,
  };
}

export function makeFunction(
  name: string,
  cycles: number,
  instructions: number,
  stalls: Partial<Record<StallReason, number>> = {},
): FunctionRow {
  return {
    name,
    start: '0x00010000',
    cycles,
    instructions,
    cpi: instructions ? cycles / instructions : 0,
    dominant_stall: 'load_use',
    stalls: makeStalls(stalls),
  };
}

export function makeReport(
  functions: FunctionRow[],
  overrides: { cycles?: number } = {},
): RunReport {
  const cycles = overrides.cycles ?? functions.reduce((a, f) => a + f.cycles, 0);
  const instructions = functions.reduce((a, f) => a + f.instructions, 0);
  const stalls = functions.reduce((acc, f) => {
    for (const k of Object.keys(acc) as StallReason[]) acc[k] += f.stalls[k];
    return acc;
  }, makeStalls());
  return {
    schema_version: 1,
    metadata: {
      tool: 'rvtune',
      tool_version: 'rvtune 0.1.0',
      elf: `programs/build/${functions[0]?.name ?? 'unknown'}.elf`,
      config: 'configs/default.json',
      timestamp: '2026-01-01T00:00:00Z',
      entry: '0x00010000',
      halt: 'exit',
      exit_code: 0,
    },
    config: {
      schema_version: 1,
      pipeline: {
        mul_latency: 3,
        div_latency: 12,
        load_latency: 2,
        mispredict_penalty: 3,
        branch_predictor: { type: '2bit', entries: 256 },
        icache: { size: 4096, line_size: 32, assoc: 2, miss_penalty: 10 },
        dcache: { size: 4096, line_size: 32, assoc: 2, miss_penalty: 10 },
      },
    },
    aggregate: {
      cycles,
      instructions,
      cpi: instructions ? cycles / instructions : 0,
      ipc: cycles ? instructions / cycles : 0,
      stalls,
      stall_total: Object.values(stalls).reduce((a, b) => a + b, 0),
      branches: 100,
      mispredicts: 10,
      mispredict_rate: 0.1,
      icache: { accesses: 1000, misses: 5, miss_rate: 0.005 },
      dcache: {
        accesses: 500,
        misses: 50,
        miss_rate: 0.1,
        loads: 300,
        stores: 200,
        load_misses: 30,
        store_misses: 20,
      },
    },
    functions,
    basic_blocks: [],
  };
}
