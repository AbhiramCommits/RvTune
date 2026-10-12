// Run comparison math, mirroring tools/diff_runs.py.
import { pctChange } from './format';
import type { RunReport, StallMap } from '../types';

export interface CounterDiff {
  counter: string;
  before: number;
  after: number;
  delta: number;
  pctChange: number;
}

export interface FunctionDiff {
  name: string;
  beforeCycles: number;
  afterCycles: number;
  deltaCycles: number;
  pctChange: number;
  beforeCpi: number;
  afterCpi: number;
  tag: 'improved' | 'regressed' | 'unchanged';
}

export interface RunDiff {
  counters: CounterDiff[];
  functions: FunctionDiff[];
  speedupPct: number;
}

function stall(report: RunReport, key: string): number {
  const map = report.aggregate.stalls as unknown as Record<string, number>;
  return map[key] ?? 0;
}

export function leafCounters(report: RunReport): Record<string, number> {
  const agg = report.aggregate;
  const c: Record<string, number> = {
    cycles: agg.cycles,
    instructions: agg.instructions,
    cpi: agg.cpi,
    ipc: agg.ipc,
    stall_total: agg.stall_total,
    branches: agg.branches,
    mispredicts: agg.mispredicts,
    mispredict_rate: agg.mispredict_rate,
    icache_misses: agg.icache.misses,
    icache_miss_rate: agg.icache.miss_rate,
    dcache_misses: agg.dcache.misses,
    dcache_miss_rate: agg.dcache.miss_rate,
  };
  for (const k of ['load_use', 'muldiv', 'icache_miss', 'dcache_miss', 'branch_mispredict']) {
    c[`stall_${k}`] = stall(report, k);
  }
  return c;
}

function counterDiff(before: RunReport, after: RunReport): CounterDiff[] {
  const cb = leafCounters(before);
  const ca = leafCounters(after);
  return Object.keys(cb).map((counter) => ({
    counter,
    before: cb[counter],
    after: ca[counter],
    delta: ca[counter] - cb[counter],
    pctChange: pctChange(cb[counter], ca[counter]),
  }));
}

function functionDiff(before: RunReport, after: RunReport): FunctionDiff[] {
  const fb = new Map(before.functions.map((f) => [f.name, f]));
  const fa = new Map(after.functions.map((f) => [f.name, f]));
  const names = Array.from(new Set([...fb.keys(), ...fa.keys()])).sort();
  return names
    .map((name) => {
      const b = fb.get(name) ?? { cycles: 0, cpi: 0 };
      const a = fa.get(name) ?? { cycles: 0, cpi: 0 };
      const delta = a.cycles - b.cycles;
      const tag: FunctionDiff['tag'] = delta < 0 ? 'improved' : delta > 0 ? 'regressed' : 'unchanged';
      return {
        name,
        beforeCycles: b.cycles,
        afterCycles: a.cycles,
        deltaCycles: delta,
        pctChange: pctChange(b.cycles, a.cycles),
        beforeCpi: b.cpi ?? 0,
        afterCpi: a.cpi ?? 0,
        tag,
      };
    })
    .sort((x, y) => x.deltaCycles - y.deltaCycles);
}

export function diffRuns(before: RunReport, after: RunReport): RunDiff {
  const counters = counterDiff(before, after);
  const cycles = counters.find((c) => c.counter === 'cycles');
  return {
    counters,
    functions: functionDiff(before, after),
    speedupPct: cycles ? -cycles.pctChange : 0,
  };
}

export function stallTotal(stalls: StallMap): number {
  return Object.values(stalls).reduce((a, b) => a + b, 0);
}
