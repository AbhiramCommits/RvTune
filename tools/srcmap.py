#!/usr/bin/env python3
"""srcmap.py -- annotate source with per-line cycle counts.

The simulator resolves PC -> source line while running (DWARF .debug_line when
present, otherwise the ``addr,file,line`` CSV emitted by tools/miniasm.py).  A
run report therefore already contains a ``source_lines`` array; this tool joins
that with the original source and prints an annotated listing with the cycle
count in the margin and heat markers on the hottest lines.

Examples:
  python3 tools/srcmap.py --json results/matmul_before.json
  python3 tools/srcmap.py --json results/matmul_before.json --source-root .
  python3 tools/srcmap.py --trace out/matmul.trace --linemap programs/build/matmul.linemap.csv
"""
from __future__ import annotations

import argparse
import os
import sys
from collections import defaultdict


def load_source_lines(report):
    by_line = defaultdict(lambda: {"cycles": 0, "instructions": 0})
    for row in report.get("source_lines", []):
        key = (row["file"], int(row["line"]))
        by_line[key]["cycles"] += row["cycles"]
        by_line[key]["instructions"] += row["instructions"]
    return by_line


def load_linemap(path):
    """addr -> (file, line)."""
    m = {}
    if not path:
        return m
    with open(path) as f:
        for raw in f:
            raw = raw.strip()
            if not raw or raw.startswith("#"):
                continue
            addr, file, line = raw.split(",")
            m[int(addr, 0)] = (file, int(line))
    return m


def count_executions_from_trace(trace_path, linemap):
    counts = defaultdict(int)
    with open(trace_path) as f:
        for line in f:
            parts = line.split()
            if len(parts) < 2:
                continue
            addr = int(parts[1], 16)
            if addr in linemap:
                counts[linemap[addr]] += 1
    return counts


def annotate(source_root, by_line, top_files):
    # Group by file, compute total cycles per file.
    per_file = defaultdict(int)
    for (file, _line), v in by_line.items():
        per_file[file] += v["cycles"]
    files = sorted(per_file, key=lambda f: per_file[f], reverse=True)
    if top_files:
        files = files[:top_files]

    for file in files:
        path = file if os.path.isabs(file) else os.path.join(source_root, file)
        print(f"\n=== {file}  ({per_file[file]} cycles) ===")
        print(f"{'cycles':>10}  {'line':>5}  source")
        if not os.path.exists(path):
            print(f"    (source file not found: {path})")
            for (f2, line), v in sorted(by_line.items()):
                if f2 == file:
                    print(f"{v['cycles']:>10}  {line:>5}  <unavailable>")
            continue
        max_cycles = max((v["cycles"] for (f2, _l), v in by_line.items() if f2 == file),
                         default=0)
        with open(path) as src:
            for lineno, text in enumerate(src, start=1):
                v = by_line.get((file, lineno))
                if not v or v["cycles"] == 0:
                    print(f"{'':>10}  {lineno:>5}  {text.rstrip()}")
                    continue
                heat = ""
                if max_cycles and v["cycles"] >= max_cycles * 0.75:
                    heat = "  *** HOT ***"
                print(f"{v['cycles']:>10}  {lineno:>5}  {text.rstrip()}{heat}")


def main(argv=None):
    ap = argparse.ArgumentParser(description="Annotated source with cycles")
    ap.add_argument("--json", help="rvtune JSON report with source_lines")
    ap.add_argument("--trace", help="instruction trace (execution-count fallback)")
    ap.add_argument("--linemap", help="addr,file,line CSV")
    ap.add_argument("--source-root", default=".", help="root for relative source paths")
    ap.add_argument("--top-files", type=int, default=5)
    args = ap.parse_args(argv)

    import json
    if args.json:
        with open(args.json) as f:
            report = json.load(f)
        if not report.get("source_lines"):
            print("srcmap: report has no 'source_lines' (pass --linemap to the simulator)",
                  file=sys.stderr)
            return 1
        by_line = load_source_lines(report)
    elif args.trace and args.linemap:
        linemap = load_linemap(args.linemap)
        counts = count_executions_from_trace(args.trace, linemap)
        by_line = defaultdict(lambda: {"cycles": 0, "instructions": 0})
        for key, n in counts.items():
            by_line[key]["instructions"] += n
    else:
        ap.error("provide either --json or both --trace and --linemap")

    annotate(args.source_root, by_line, args.top_files)
    return 0


if __name__ == "__main__":
    sys.exit(main())
