import { useCallback, useEffect, useMemo, useState } from 'react';
import type { ChangeEvent, DragEvent } from 'react';
import './App.css';
import type { RunReport } from './types';
import { isRunReport, STALL_REASONS } from './types';
import { SAMPLES } from './samples';
import { StatCard } from './components/StatCard';
import { HotspotTable } from './components/HotspotTable';
import { StallBreakdown } from './components/StallBreakdown';
import { SourceView } from './components/SourceView';
import { CompareView } from './components/CompareView';
import { fmtNum, fmtPct, fmtFloat } from './lib/format';
import { stallTotal } from './lib/diff';

type Tab = 'dashboard' | 'hotspots' | 'stalls' | 'source' | 'compare';

const TABS: { id: Tab; label: string }[] = [
  { id: 'dashboard', label: 'Summary' },
  { id: 'hotspots', label: 'Hotspots' },
  { id: 'stalls', label: 'Stalls' },
  { id: 'source', label: 'Source' },
  { id: 'compare', label: 'Compare' },
];

async function loadSample(file: string): Promise<RunReport> {
  const res = await fetch(`/samples/${file}`);
  const json = (await res.json()) as unknown;
  if (!isRunReport(json)) throw new Error(`not a rvtune report: ${file}`);
  return json;
}

export default function App() {
  const [tab, setTab] = useState<Tab>('dashboard');
  const [runs, setRuns] = useState<RunReport[]>([]);
  const [activeIndex, setActiveIndex] = useState(0);
  const [compareA, setCompareA] = useState(0);
  const [compareB, setCompareB] = useState(0);
  const [selectedFunction, setSelectedFunction] = useState<string | undefined>();
  const [sourceFile, setSourceFile] = useState<string | undefined>();
  const [sourceText, setSourceText] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);

  const active = runs[activeIndex];

  const addRun = useCallback((report: RunReport) => {
    setRuns((prev) => [...prev, report]);
  }, []);

  // Load the bundled samples on first render so the app shows real numbers.
  useEffect(() => {
    (async () => {
      try {
        const loaded: RunReport[] = [];
        for (const s of SAMPLES) loaded.push(await loadSample(s.file));
        setRuns(loaded);
        setCompareA(0);
        setCompareB(1);
      } catch (e) {
        setError(String(e));
      }
    })();
  }, []);

  // Fetch source text for the annotated view.
  useEffect(() => {
    if (!sourceFile) {
      setSourceText(null);
      return;
    }
    let cancelled = false;
    fetch(`/samples/${sourceFile}`)
      .then((r) => (r.ok ? r.text() : Promise.reject(new Error('not bundled'))))
      .then((t) => !cancelled && setSourceText(t))
      .catch(() => !cancelled && setSourceText(null));
    return () => {
      cancelled = true;
    };
  }, [sourceFile]);

  const onDrop = useCallback(
    async (e: DragEvent) => {
      e.preventDefault();
      for (const file of Array.from(e.dataTransfer.files)) {
        try {
          const json = JSON.parse(await file.text()) as unknown;
          if (!isRunReport(json)) throw new Error(`${file.name} is not a run report`);
          addRun(json);
          setActiveIndex(runs.length);
        } catch (err) {
          setError(String(err));
        }
      }
    },
    [addRun, runs.length],
  );

  const onFileInput = useCallback(
    async (e: ChangeEvent<HTMLInputElement>) => {
      const file = e.target.files?.[0];
      if (!file) return;
      try {
        const json = JSON.parse(await file.text()) as unknown;
        if (!isRunReport(json)) throw new Error(`${file.name} is not a run report`);
        addRun(json);
        setActiveIndex(runs.length);
      } catch (err) {
        setError(String(err));
      }
    },
    [addRun, runs.length],
  );

  const sourceFiles = useMemo(() => {
    if (!active?.source_lines) return [];
    return Array.from(new Set(active.source_lines.map((r) => r.file)));
  }, [active]);

  useEffect(() => {
    if (sourceFiles.length && !sourceFile) setSourceFile(sourceFiles[0]);
  }, [sourceFiles, sourceFile]);

  const aggregate = active?.aggregate;
  const selectedFn = active?.functions.find((f) => f.name === selectedFunction);

  if (!active) {
    return (
      <div className="app" onDrop={onDrop} onDragOver={(e) => e.preventDefault()}>
        <h1>rv-tune performance UI</h1>
        <p>{error ? `Error: ${error}` : 'Loading bundled sample runs…'}</p>
        <input type="file" accept=".json" onChange={onFileInput} />
        <p>…or drag and drop an rvtune JSON report here.</p>
      </div>
    );
  }

  return (
    <div className="app" onDrop={onDrop} onDragOver={(e) => e.preventDefault()}>
      <header>
        <h1>rv-tune performance UI</h1>
        <nav className="tabs">
          {TABS.map((t) => (
            <button key={t.id} className={tab === t.id ? 'active' : ''}
                    onClick={() => setTab(t.id)}>
              {t.label}
            </button>
          ))}
        </nav>
        <div className="run-picker">
          <label>
            run:{' '}
            <select value={activeIndex} onChange={(e) => setActiveIndex(Number(e.target.value))}>
              {runs.map((r, i) => (
                <option key={i} value={i}>
                  {r.metadata.elf.split('/').pop()}
                </option>
              ))}
            </select>
          </label>
          <input type="file" accept=".json" onChange={onFileInput} />
        </div>
      </header>

      {error ? <p className="error">Error: {error}</p> : null}

      {tab === 'dashboard' && aggregate ? (
        <section>
          <div className="stat-row">
            <StatCard label="cycles" value={fmtNum(aggregate.cycles)} accent="#4f8cff" />
            <StatCard label="instructions" value={fmtNum(aggregate.instructions)} accent="#00bbf9" />
            <StatCard label="CPI" value={fmtFloat(aggregate.cpi)} accent="#ff9f43" />
            <StatCard label="mispredict rate" value={fmtPct(aggregate.mispredict_rate)}
                      sub={`${fmtNum(aggregate.mispredicts)} / ${fmtNum(aggregate.branches)} branches`}
                      accent="#9b5de5" />
            <StatCard label="I$ miss rate" value={fmtPct(aggregate.icache.miss_rate)}
                      sub={`${fmtNum(aggregate.icache.misses)} misses`} accent="#f15bb5" />
            <StatCard label="D$ miss rate" value={fmtPct(aggregate.dcache.miss_rate)}
                      sub={`${fmtNum(aggregate.dcache.misses)} misses`} accent="#00b894" />
          </div>
          <p className="meta">
            {active.metadata.elf} | config {active.metadata.config} | halt {active.metadata.halt} |
            exit {active.metadata.exit_code} | built {active.metadata.timestamp}
          </p>
        </section>
      ) : null}

      {tab === 'hotspots' ? (
        <section>
          <HotspotTable
            rows={active.functions}
            totalCycles={aggregate?.cycles ?? 0}
            selected={selectedFunction}
            onSelect={setSelectedFunction}
          />
          {selectedFn ? (
            <div className="drilldown">
              <h3>{selectedFn.name} stall breakdown</h3>
              <StallBreakdown stalls={selectedFn.stalls} />
            </div>
          ) : (
            <p>Click a function to drill into its stall breakdown.</p>
          )}
        </section>
      ) : null}

      {tab === 'stalls' && aggregate ? (
        <section>
          <h3>Whole-run stall breakdown ({fmtNum(stallTotal(aggregate.stalls))} cycles)</h3>
          <StallBreakdown stalls={aggregate.stalls} />
          <h3>Per-function</h3>
          {active.functions.map((f) => (
            <div key={f.name} className="fn-stall">
              <div className="section-title">{f.name}</div>
              <StallBreakdown stalls={f.stalls} width={300} height={18} />
            </div>
          ))}
        </section>
      ) : null}

      {tab === 'source' && active.source_lines ? (
        <section>
          <label>
            file:{' '}
            <select value={sourceFile} onChange={(e) => setSourceFile(e.target.value)}>
              {sourceFiles.map((f) => (
                <option key={f} value={f}>
                  {f}
                </option>
              ))}
            </select>
          </label>
          <SourceView
            fileName={sourceFile ?? ''}
            source={sourceText}
            rows={active.source_lines}
          />
        </section>
      ) : null}

      {tab === 'compare' && runs.length >= 2 ? (
        <section>
          <div className="compare-pickers">
            <label>
              before:{' '}
              <select value={compareA} onChange={(e) => setCompareA(Number(e.target.value))}>
                {runs.map((r, i) => (
                  <option key={i} value={i}>{r.metadata.elf.split('/').pop()}</option>
                ))}
              </select>
            </label>
            <label>
              after:{' '}
              <select value={compareB} onChange={(e) => setCompareB(Number(e.target.value))}>
                {runs.map((r, i) => (
                  <option key={i} value={i}>{r.metadata.elf.split('/').pop()}</option>
                ))}
              </select>
            </label>
          </div>
          <CompareView before={runs[compareA]} after={runs[compareB]} />
        </section>
      ) : null}

      <footer>
        stall reasons: {STALL_REASONS.join(', ')}
      </footer>
    </div>
  );
}
