# rv-tune UI

A Vite + React + TypeScript app for exploring `rvtune` performance reports.

## Run

```sh
npm install
npm run dev        # http://localhost:5173
npm test -- --run  # Vitest + React Testing Library
npm run build      # type-check + production build
```

## What it shows

* **Summary** – cycles, instructions, CPI, branch-mispredict rate and I$/D$ miss
  rates as stat cards.
* **Hotspots** – a sortable per-function table (cycles / instructions / CPI /
  stalls); click a function to see its stall breakdown.
* **Stalls** – stacked SVG breakdown of load-use, mul/div, I$ miss, D$ miss and
  mispredict cycles, for the whole run and per function.
* **Source** – annotated source with per-line cycle counts, hottest lines
  heat-shaded.
* **Compare** – pick a before/after run to get per-counter deltas and a
  per-function regression/improvement list (the same maths as
  `tools/diff_runs.py`).

## Data

Reports are the JSON emitted by `rvtune run <elf> --timing --json out.json`.
Bundled samples live in `public/samples/` and are refreshed from `results/` with:

```sh
../scripts/copy_samples.sh
```

You can also drag and drop any rvtune JSON report onto the window.
