import { describe, expect, it } from 'vitest';
import { fmtNum, fmtPct, fmtFloat, fmtDelta, pctChange, heatColor } from './format';

describe('format helpers', () => {
  it('formats integers with thousands separators', () => {
    expect(fmtNum(8386560)).toBe('8,386,560');
    expect(fmtNum(0)).toBe('0');
  });

  it('formats a fraction as a percentage', () => {
    expect(fmtPct(0.1252)).toBe('12.52%');
    expect(fmtPct(0.5, 0)).toBe('50%');
  });

  it('computes signed percentage change', () => {
    expect(pctChange(100, 90)).toBeCloseTo(-10);
    expect(pctChange(100, 110)).toBeCloseTo(10);
    expect(pctChange(0, 0)).toBe(0);
  });

  it('prefixes deltas with a sign', () => {
    expect(fmtDelta(-35217)).toBe('-35,217');
    expect(fmtDelta(5)).toBe('+5');
  });

  it('produces a cool-to-hot colour ramp', () => {
    expect(heatColor(0)).toContain('hsl(210');
    expect(heatColor(1)).toContain('hsl(0');
    expect(fmtFloat(1.21753)).toBe('1.218');
  });
});
