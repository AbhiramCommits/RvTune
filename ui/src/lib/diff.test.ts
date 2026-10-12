import { describe, expect, it } from 'vitest';
import { diffRuns, leafCounters, stallTotal } from './diff';
import { makeFunction, makeReport } from '../test/fixtures';

describe('run diffing', () => {
  it('computes per-counter deltas and speedup', () => {
    const before = makeReport([makeFunction('matmul', 1000, 800, { muldiv: 200 })]);
    const after = makeReport([makeFunction('matmul', 900, 850, { muldiv: 50 })]);
    const diff = diffRuns(before, after);
    const cycles = diff.counters.find((c) => c.counter === 'cycles')!;
    expect(cycles.delta).toBe(-100);
    expect(cycles.pctChange).toBeCloseTo(-10);
    expect(diff.speedupPct).toBeCloseTo(10);
  });

  it('classifies functions as improved or regressed', () => {
    const before = makeReport([
      makeFunction('fast', 100, 100),
      makeFunction('slow', 100, 100),
    ]);
    const after = makeReport([
      makeFunction('fast', 80, 100),
      makeFunction('slow', 130, 100),
    ]);
    const diff = diffRuns(before, after);
    const fast = diff.functions.find((f) => f.name === 'fast')!;
    const slow = diff.functions.find((f) => f.name === 'slow')!;
    expect(fast.tag).toBe('improved');
    expect(slow.tag).toBe('regressed');
    // sorted worst-first by delta
    expect(diff.functions[0].name).toBe('fast');
  });

  it('exposes the raw leaf counters', () => {
    const report = makeReport([makeFunction('f', 100, 50, { dcache_miss: 20 })]);
    const c = leafCounters(report);
    expect(c.cycles).toBe(100);
    expect(c.instructions).toBe(50);
    expect(c.stall_dcache_miss).toBe(20);
    expect(stallTotal(report.aggregate.stalls)).toBe(20);
  });
});
