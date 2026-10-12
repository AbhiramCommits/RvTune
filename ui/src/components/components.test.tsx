import { describe, expect, it, vi } from 'vitest';
import { fireEvent, render, screen } from '@testing-library/react';
import { HotspotTable, sortFunctions } from './HotspotTable';
import { StallBreakdown, stallPercentages } from './StallBreakdown';
import { CompareView } from './CompareView';
import { StatCard } from './StatCard';
import { heatLevel } from './SourceView';
import { makeFunction, makeReport } from '../test/fixtures';

describe('HotspotTable', () => {
  const rows = [
    makeFunction('alpha', 100, 50),
    makeFunction('beta', 400, 200),
    makeFunction('gamma', 250, 100),
  ];

  it('sorts functions by cycles descending', () => {
    const sorted = sortFunctions(rows, 'cycles', 'desc');
    expect(sorted.map((r) => r.name)).toEqual(['beta', 'gamma', 'alpha']);
  });

  it('sorts by name ascending', () => {
    const sorted = sortFunctions(rows, 'name', 'asc');
    expect(sorted.map((r) => r.name)).toEqual(['alpha', 'beta', 'gamma']);
  });

  it('renders all rows and reacts to header clicks', () => {
    render(<HotspotTable rows={rows} totalCycles={750} />);
    expect(screen.getByTestId('hotspot-beta')).toBeInTheDocument();
    // click "function" header to sort ascending by name
    fireEvent.click(screen.getByText(/function/));
    const names = screen.getAllByRole('row').slice(1).map((r) => r.textContent);
    expect(names[0]).toContain('alpha');
  });

  it('invokes onSelect when a row is clicked', () => {
    const onSelect = vi.fn();
    render(<HotspotTable rows={rows} totalCycles={750} onSelect={onSelect} />);
    fireEvent.click(screen.getByTestId('hotspot-gamma'));
    expect(onSelect).toHaveBeenCalledWith('gamma');
  });
});

describe('StallBreakdown', () => {
  it('computes percentages that sum to one', () => {
    const slices = stallPercentages({
      load_use: 10,
      muldiv: 20,
      icache_miss: 0,
      dcache_miss: 30,
      branch_mispredict: 40,
    });
    const sum = slices.reduce((a, s) => a + s.pct, 0);
    expect(sum).toBeCloseTo(1);
    expect(slices.find((s) => s.reason === 'muldiv')!.pct).toBeCloseTo(0.2);
  });

  it('renders an svg with a title per segment', () => {
    render(
      <StallBreakdown
        stalls={{ load_use: 5, muldiv: 0, icache_miss: 0, dcache_miss: 0, branch_mispredict: 0 }}
      />,
    );
    expect(screen.getByRole('img', { name: /stall breakdown/i })).toBeInTheDocument();
  });
});

describe('CompareView', () => {
  it('shows the measured speedup and the regression list', () => {
    const before = makeReport([makeFunction('loop', 870637, 715100)]);
    const after = makeReport([makeFunction('loop', 835420, 750947)]);
    render(<CompareView before={before} after={after} />);
    expect(screen.getByTestId('speedup').textContent).toMatch(/4\.04/);
    expect(screen.getByTestId('fn-improved')).toBeInTheDocument();
  });
});

describe('StatCard', () => {
  it('renders label, value and sub text', () => {
    render(<StatCard label="cycles" value="870,637" sub="CPI 1.217" />);
    expect(screen.getByText('cycles')).toBeInTheDocument();
    expect(screen.getByText('870,637')).toBeInTheDocument();
    expect(screen.getByText('CPI 1.217')).toBeInTheDocument();
  });
});

describe('heatLevel', () => {
  it('normalises a line to 0..1 and clamps', () => {
    expect(heatLevel(50, 100)).toBeCloseTo(0.5);
    expect(heatLevel(200, 100)).toBe(1);
    expect(heatLevel(10, 0)).toBe(0);
  });
});
