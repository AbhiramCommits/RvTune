import { useState } from 'react';
import type { FunctionRow } from '../types';
import { stallTotal } from '../lib/diff';
import { fmtNum, fmtFloat, fmtPct } from '../lib/format';

export type HotspotSortKey = 'name' | 'cycles' | 'instructions' | 'cpi' | 'stalls';

export function sortFunctions(
  rows: FunctionRow[],
  key: HotspotSortKey,
  dir: 'asc' | 'desc' = 'desc',
): FunctionRow[] {
  const value = (r: FunctionRow): number | string => {
    switch (key) {
      case 'name':
        return r.name;
      case 'cycles':
        return r.cycles;
      case 'instructions':
        return r.instructions;
      case 'cpi':
        return r.cpi;
      case 'stalls':
        return stallTotal(r.stalls);
    }
  };
  const sorted = [...rows].sort((a, b) => {
    const va = value(a);
    const vb = value(b);
    if (typeof va === 'string' || typeof vb === 'string') {
      return String(va).localeCompare(String(vb));
    }
    return va - vb;
  });
  return dir === 'desc' ? sorted.reverse() : sorted;
}

interface Props {
  rows: FunctionRow[];
  totalCycles: number;
  selected?: string;
  onSelect?: (name: string) => void;
}

const COLUMNS: { key: HotspotSortKey; label: string }[] = [
  { key: 'name', label: 'function' },
  { key: 'cycles', label: 'cycles' },
  { key: 'instructions', label: 'instructions' },
  { key: 'cpi', label: 'CPI' },
  { key: 'stalls', label: 'stall cycles' },
];

export function HotspotTable({ rows, totalCycles, selected, onSelect }: Props) {
  const [sortKey, setSortKey] = useState<HotspotSortKey>('cycles');
  const [dir, setDir] = useState<'asc' | 'desc'>('desc');
  const sorted = sortFunctions(rows, sortKey, dir);

  const click = (key: HotspotSortKey) => {
    if (key === sortKey) {
      setDir(dir === 'desc' ? 'asc' : 'desc');
    } else {
      setSortKey(key);
      setDir(key === 'name' ? 'asc' : 'desc');
    }
  };

  return (
    <table className="data-table" data-testid="hotspot-table">
      <thead>
        <tr>
          {COLUMNS.map((c) => (
            <th key={c.key} onClick={() => click(c.key)} className="sortable">
              {c.label}
              {sortKey === c.key ? (dir === 'desc' ? ' \u25bc' : ' \u25b2') : ''}
            </th>
          ))}
          <th>% total</th>
          <th>dominant stall</th>
        </tr>
      </thead>
      <tbody>
        {sorted.map((r) => (
          <tr
            key={r.name}
            className={selected === r.name ? 'selected' : ''}
            onClick={() => onSelect?.(r.name)}
            data-testid={`hotspot-${r.name}`}
          >
            <td>{r.name}</td>
            <td className="num">{fmtNum(r.cycles)}</td>
            <td className="num">{fmtNum(r.instructions)}</td>
            <td className="num">{fmtFloat(r.cpi)}</td>
            <td className="num">{fmtNum(stallTotal(r.stalls))}</td>
            <td className="num">{fmtPct(totalCycles ? r.cycles / totalCycles : 0)}</td>
            <td>{r.dominant_stall}</td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}
