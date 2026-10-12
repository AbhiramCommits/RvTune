import type { RunReport } from '../types';
import { diffRuns } from '../lib/diff';
import { fmtNum, fmtFloat } from '../lib/format';

interface Props {
  before: RunReport;
  after: RunReport;
}

export function CompareView({ before, after }: Props) {
  const diff = diffRuns(before, after);
  return (
    <div className="compare-view" data-testid="compare-view">
      <h3>
        {before.metadata.elf.split('/').pop()} vs {after.metadata.elf.split('/').pop()}
      </h3>
      <p className="speedup" data-testid="speedup">
        Cycle speedup: {fmtFloat(diff.speedupPct, 2)}%
      </p>

      <table className="data-table">
        <thead>
          <tr>
            <th>counter</th>
            <th className="num">before</th>
            <th className="num">after</th>
            <th className="num">delta</th>
            <th className="num">% change</th>
          </tr>
        </thead>
        <tbody>
          {diff.counters.map((c) => (
            <tr key={c.counter}>
              <td>{c.counter}</td>
              <td className="num">{fmtNum(c.before)}</td>
              <td className="num">{fmtNum(c.after)}</td>
              <td className="num">{fmtNum(c.delta)}</td>
              <td className="num">{fmtFloat(c.pctChange, 2)}%</td>
            </tr>
          ))}
        </tbody>
      </table>

      <h4>Per-function regressions / improvements</h4>
      <ul className="fn-diff" data-testid="fn-diff">
        {diff.functions.map((f) => (
          <li key={f.name} className={f.tag} data-testid={`fn-${f.tag}`}>
            <strong>{f.name}</strong>: {fmtNum(f.beforeCycles)} &rarr; {fmtNum(f.afterCycles)}{' '}
            ({f.deltaCycles >= 0 ? '+' : ''}
            {fmtNum(f.deltaCycles)}, {f.tag})
          </li>
        ))}
      </ul>
    </div>
  );
}
