#!/usr/bin/env python3
"""diff_runs.py -- compare two rvtune runs (before/after a tuning change).

Prints per-counter deltas and percentage changes, per-function regressions and
improvements, and exits non-zero when a regression exceeds a configurable
threshold so CI can gate performance.

Examples:
  python3 tools/diff_runs.py results/matmul_before.json results/matmul_after.json
  python3 tools/diff_runs.py before.json after.json --threshold-pct 2 --json diff.json
"""
from __future__ import annotations

import argparse
import json
import sys


def load(path):
    with open(path) as f:
        return json.load(f)


def pct_change(before, after):
    if before == 0:
        return 0.0 if after == 0 else float("inf")
    return 100.0 * (after - before) / before


def leaf_counters(report):
    agg = report["aggregate"]
    c = {
        "cycles": agg["cycles"],
        "instructions": agg["instructions"],
        "cpi": agg["cpi"],
        "ipc": agg["ipc"],
        "stall_total": agg.get("stall_total", 0),
        "branches": agg.get("branches", 0),
        "mispredicts": agg.get("mispredicts", 0),
        "mispredict_rate": agg.get("mispredict_rate", 0.0),
        "icache_misses": agg["icache"]["misses"],
        "icache_miss_rate": agg["icache"]["miss_rate"],
        "dcache_misses": agg["dcache"]["misses"],
        "dcache_miss_rate": agg["dcache"]["miss_rate"],
    }
    for k in ["load_use", "muldiv", "icache_miss", "dcache_miss", "branch_mispredict",
              "redirect", "memory_busy"]:
        c["stall_" + k] = agg["stalls"].get(k, 0)
    return c


def fmt(x):
    if isinstance(x, float):
        return f"{x:.4f}"
    return str(x)


def build_diff(before, after):
    cb = leaf_counters(before)
    ca = leaf_counters(after)
    counters = []
    for k in cb:
        counters.append({
            "counter": k,
            "before": cb[k],
            "after": ca[k],
            "delta": ca[k] - cb[k] if not isinstance(cb[k], float) else round(ca[k] - cb[k], 6),
            "pct_change": pct_change(cb[k], ca[k]),
        })
    # per-function
    fb = {f["name"]: f for f in before.get("functions", [])}
    fa = {f["name"]: f for f in after.get("functions", [])}
    names = sorted(set(fb) | set(fa))
    functions = []
    for n in names:
        b = fb.get(n, {"cycles": 0, "instructions": 0, "cpi": 0.0})
        a = fa.get(n, {"cycles": 0, "instructions": 0, "cpi": 0.0})
        functions.append({
            "name": n,
            "before_cycles": b["cycles"],
            "after_cycles": a["cycles"],
            "delta_cycles": a["cycles"] - b["cycles"],
            "pct_change": pct_change(b["cycles"], a["cycles"]),
            "before_cpi": b.get("cpi", 0.0),
            "after_cpi": a.get("cpi", 0.0),
        })
    functions.sort(key=lambda f: f["delta_cycles"])
    return counters, functions


def render(counters, functions, threshold):
    print(f"{'counter':<24} {'before':>14} {'after':>14} {'delta':>14} {'%change':>10}")
    print("-" * 80)
    for c in counters:
        flag = ""
        if c["counter"] == "cycles" and c["pct_change"] > threshold:
            flag = "  <-- regression"
        print(f"{c['counter']:<24} {fmt(c['before']):>14} {fmt(c['after']):>14} "
              f"{fmt(c['delta']):>14} {c['pct_change']:>9.2f}%{flag}")

    print("\nPer-function (sorted by cycle delta, biggest improvement first):")
    print(f"{'function':<24} {'before':>12} {'after':>12} {'delta':>12} {'%change':>10}")
    print("-" * 74)
    for f in functions:
        tag = "improved" if f["delta_cycles"] < 0 else ("regressed" if f["delta_cycles"] > 0 else "")
        print(f"{f['name']:<24} {f['before_cycles']:>12} {f['after_cycles']:>12} "
              f"{f['delta_cycles']:>12} {f['pct_change']:>9.2f}%  {tag}")


def main(argv=None):
    ap = argparse.ArgumentParser(description="Diff two rvtune runs")
    ap.add_argument("before")
    ap.add_argument("after")
    ap.add_argument("--threshold-pct", type=float, default=5.0,
                    help="fail if aggregate cycles regress by more than this %% (default 5)")
    ap.add_argument("--json", help="write the diff as JSON")
    args = ap.parse_args(argv)

    before, after = load(args.before), load(args.after)
    counters, functions = build_diff(before, after)
    render(counters, functions, args.threshold_pct)

    cycles = next(c for c in counters if c["counter"] == "cycles")
    speedup = -cycles["pct_change"]
    print(f"\nCycle change: {cycles['delta']} ({cycles['pct_change']:+.2f}%), "
          f"speedup {speedup:+.2f}%")

    if args.json:
        with open(args.json, "w") as f:
            json.dump({"counters": counters, "functions": functions,
                       "speedup_pct": speedup, "threshold_pct": args.threshold_pct},
                      f, indent=2)

    if cycles["pct_change"] > args.threshold_pct:
        print(f"\nFAIL: cycle regression {cycles['pct_change']:.2f}% exceeds threshold "
              f"{args.threshold_pct:.2f}%", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
