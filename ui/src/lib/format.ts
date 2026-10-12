// Formatting helpers shared by the views and exercised by the unit tests.

export function fmtNum(n: number): string {
  if (!Number.isFinite(n)) return 'n/a';
  return Math.round(n).toLocaleString('en-US');
}

export function fmtPct(fraction: number, digits = 2): string {
  if (!Number.isFinite(fraction)) return 'n/a';
  return `${(fraction * 100).toFixed(digits)}%`;
}

export function fmtFloat(n: number, digits = 3): string {
  if (!Number.isFinite(n)) return 'n/a';
  return n.toFixed(digits);
}

export function fmtDelta(n: number): string {
  const s = fmtNum(Math.abs(n));
  return n < 0 ? `-${s}` : `+${s}`;
}

// pctChange(before, after) -> signed percentage difference.
export function pctChange(before: number, after: number): number {
  if (before === 0) return after === 0 ? 0 : Infinity;
  return (100 * (after - before)) / before;
}

// Heat colour for a 0..1 intensity (0 = cool, 1 = hot).
export function heatColor(intensity: number): string {
  const t = Math.max(0, Math.min(1, intensity));
  const hue = 210 - 210 * t; // 210 (blue) -> 0 (red)
  return `hsl(${hue.toFixed(0)}, 85%, ${(70 - 20 * t).toFixed(0)}%)`;
}
