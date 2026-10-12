#!/usr/bin/env python3
"""Timing-regression gate.

Compares freshly measured counters against committed baselines in
tests/baselines/ and fails if any program's cycles drift by more than the
tolerance (default 0.5%).

Usage:
  python3 scripts/timing_regression.py [--tolerance 0.5]
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASELINE = os.path.join(ROOT, "tests", "baselines")
SIM = os.path.join(ROOT, "build", "rvtune")
PROGRAMS = os.path.join(ROOT, "programs", "build")
CONFIG = os.path.join(ROOT, "configs", "default.json")
FIELDS = ["cycles", "instructions"]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tolerance", type=float, default=0.5,
                    help="allowed absolute percentage drift (default 0.5)")
    args = ap.parse_args(argv)

    baselines = sorted(glob.glob(os.path.join(BASELINE, "*.json")))
    if not baselines:
        print("timing_regression: no baselines found", file=sys.stderr)
        return 2

    failures = 0
    print(f"{'program':<16} {'field':<14} {'baseline':>14} {'current':>14} {'drift':>9}")
    with tempfile.TemporaryDirectory() as tmp:
        for base_path in baselines:
            name = os.path.splitext(os.path.basename(base_path))[0]
            elf = os.path.join(PROGRAMS, name + ".elf")
            if not os.path.exists(elf):
                print(f"  skip {name}: no ELF")
                continue
            out = os.path.join(tmp, name + ".json")
            subprocess.run([SIM, "run", elf, "--timing", "--config", CONFIG,
                            "--json", out], check=True, capture_output=True)
            with open(base_path) as f:
                base = json.load(f)["aggregate"]
            with open(out) as f:
                cur = json.load(f)["aggregate"]
            for field in FIELDS:
                b = base[field]
                c = cur[field]
                drift = 0.0 if b == 0 else 100.0 * (c - b) / b
                flag = ""
                if abs(drift) > args.tolerance:
                    flag = "  <-- FAIL"
                    failures += 1
                print(f"{name:<16} {field:<14} {b:>14} {c:>14} {drift:>8.3f}%{flag}")

    if failures:
        print(f"\nFAIL: {failures} counter(s) drifted beyond {args.tolerance}%",
              file=sys.stderr)
        return 1
    print("\nOK: all counters within tolerance")
    return 0


if __name__ == "__main__":
    sys.exit(main())
