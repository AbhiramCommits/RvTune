import type { SourceRow } from '../types';
import { fmtNum, heatColor } from '../lib/format';

// 0..1 intensity of a line relative to the hottest line.
export function heatLevel(cycles: number, max: number): number {
  if (max <= 0) return 0;
  return Math.max(0, Math.min(1, cycles / max));
}

interface Props {
  fileName: string;
  source: string | null;
  rows: SourceRow[];
}

export function SourceView({ fileName, source, rows }: Props) {
  const byLine = new Map<number, SourceRow>();
  let max = 0;
  for (const r of rows) {
    if (r.file !== fileName && !r.file.endsWith(fileName)) continue;
    byLine.set(r.line, r);
    max = Math.max(max, r.cycles);
  }
  const lines = source ? source.split('\n') : [];

  return (
    <div className="source-view" data-testid="source-view">
      <div className="section-title">
        {fileName} &mdash; per-line cycles (hot lines shaded)
      </div>
      <div className="source-code">
        {lines.map((text, i) => {
          const lineNo = i + 1;
          const row = byLine.get(lineNo);
          const level = row ? heatLevel(row.cycles, max) : 0;
          return (
            <div
              className="source-line"
              key={lineNo}
              style={row ? { background: heatColor(level) } : undefined}
            >
              <span className="src-cycles">
                {row ? fmtNum(row.cycles) : ''}
              </span>
              <span className="src-lineno">{lineNo}</span>
              <span className="src-text">{text}</span>
            </div>
          );
        })}
        {!source ? <p>source text not bundled for {fileName}</p> : null}
      </div>
    </div>
  );
}
