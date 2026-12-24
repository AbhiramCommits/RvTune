#!/usr/bin/env python3
"""hotspots.py -- rank functions from an rvtune JSON report.

Reads a JSON report produced by ``rvtune run --timing --json`` and emits a
ranked hotspot table as text, CSV or Markdown.

Examples:
  python3 tools/hotspots.py results/matmul_before.json
  python3 tools/hotspots.py results/matmul_before.json --by stalls --top 5
  python3 tools/hotspots.py results/matmul_before.json --format md -o hotspots.md
"""
from __future__ import annotations

import argparse
import csv
import json
import sys

STALL_KEYS = ["load_use", "muldiv", "icache_miss", "dcache_miss", "branch_mispredict",
              "redirect", "memory_busy"]


def load(path):
    with open(path) as f:
        return json.load(f)


def pct(part, whole):
    return (100.0 * part / whole) if whole else 0.0


def rows_from_report(report):
    agg = report["aggregate"]
    total_cycles = agg["cycles"]
    rows = []
    for fn in report.get("functions", []):
        stalls = fn.get("stalls", {})
        misses = stalls.get("icache_miss", 0) + stalls.get("dcache_miss", 0)
        rows.append({
            "name": fn["name"],
            "start": fn.get("start", "0x00000000"),
            "cycles": fn["cycles"],
            "pct": pct(fn["cycles"], total_cycles),
            "instructions": fn["instructions"],
            "cpi": fn.get("cpi", 0.0),
            "dominant_stall": fn.get("dominant_stall", "-"),
            "stalls": stalls,
            "misses": misses,
            "stall_total": sum(stalls.get(k, 0) for k in STALL_KEYS),
        })
    return rows


def sort_rows(rows, by):
    key = {
        "cycles": lambda r: r["cycles"],
        "stalls": lambda r: r["stall_total"],
        "misses": lambda r: r["misses"],
        "instructions": lambda r: r["instructions"],
    }[by]
    return sorted(rows, key=key, reverse=True)


def render_text(rows, top):
    lines = []
    header = f"{'function':<20} {'cycles':>12} {'%total':>7} {'insns':>12} {'CPI':>6} {'dominant stall':<17}"
    lines.append(header)
    lines.append("-" * len(header))
    for r in rows[:top]:
        lines.append(
            f"{r['name']:<20} {r['cycles']:>12} {r['pct']:>6.2f}% {r['instructions']:>12} "
            f"{r['cpi']:>6.3f} {r['dominant_stall']:<17}")
    return "\n".join(lines)


def render_csv(rows, top):
    import io
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["function", "start", "cycles", "pct_total", "instructions", "cpi",
                "dominant_stall"] + STALL_KEYS)
    for r in rows[:top]:
        w.writerow([r["name"], r["start"], r["cycles"], f"{r['pct']:.4f}",
                    r["instructions"], f"{r['cpi']:.4f}", r["dominant_stall"]]
                   + [r["stalls"].get(k, 0) for k in STALL_KEYS])
    return buf.getvalue().rstrip("\n")


def render_md(rows, top):
    lines = ["| function | cycles | %total | instructions | CPI | dominant stall |",
             "|---|---:|---:|---:|---:|---|"]
    for r in rows[:top]:
        lines.append(f"| {r['name']} | {r['cycles']} | {r['pct']:.2f}% | {r['instructions']} "
                     f"| {r['cpi']:.3f} | {r['dominant_stall']} |")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Rank rvtune hotspots")
    ap.add_argument("report", help="rvtune JSON report")
    ap.add_argument("--top", type=int, default=10)
    ap.add_argument("--by", choices=["cycles", "stalls", "misses", "instructions"],
                    default="cycles")
    ap.add_argument("--format", choices=["text", "csv", "md"], default="text")
    ap.add_argument("-o", "--out", help="write to file instead of stdout")
    args = ap.parse_args(argv)

    report = load(args.report)
    rows = sort_rows(rows_from_report(report), args.by)
    if args.format == "csv":
        out = render_csv(rows, args.top)
    elif args.format == "md":
        out = render_md(rows, args.top)
    else:
        out = render_text(rows, args.top)

    if args.out:
        with open(args.out, "w") as f:
            f.write(out + "\n")
    else:
        print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
