import type { StallMap, StallReason } from '../types';
import { STALL_COLORS, STALL_LABELS, STALL_REASONS } from '../types';
import { fmtNum, fmtPct } from '../lib/format';

export interface StallSlice {
  reason: StallReason;
  value: number;
  pct: number;
}

export function stallPercentages(stalls: StallMap): StallSlice[] {
  const total = STALL_REASONS.reduce((a, r) => a + (stalls[r] ?? 0), 0);
  return STALL_REASONS.map((reason) => {
    const value = stalls[reason] ?? 0;
    return { reason, value, pct: total ? value / total : 0 };
  });
}

interface Props {
  stalls: StallMap;
  width?: number;
  height?: number;
  title?: string;
}

export function StallBreakdown({ stalls, width = 360, height = 26, title }: Props) {
  const slices = stallPercentages(stalls);
  let x = 0;
  return (
    <div className="stall-breakdown" data-testid="stall-breakdown">
      {title ? <div className="section-title">{title}</div> : null}
      <svg width={width} height={height} role="img" aria-label="stall breakdown">
        <rect x={0} y={0} width={width} height={height} fill="#1c2333" />
        {slices.map((s) => {
          const w = s.pct * width;
          const rect = (
            <rect key={s.reason} x={x} y={0} width={w} height={height}
                  fill={STALL_COLORS[s.reason]}>
              <title>{`${STALL_LABELS[s.reason]}: ${s.value} cycles (${fmtPct(s.pct)})`}</title>
            </rect>
          );
          x += w;
          return rect;
        })}
      </svg>
      <ul className="legend">
        {slices.map((s) => (
          <li key={s.reason}>
            <span className="swatch" style={{ background: STALL_COLORS[s.reason] }} />
            {STALL_LABELS[s.reason]}: {fmtNum(s.value)} ({fmtPct(s.pct)})
          </li>
        ))}
      </ul>
    </div>
  );
}
