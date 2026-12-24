#!/usr/bin/env python3
"""blocks.py -- basic-block view reconstructed from an instruction trace.

Basic blocks are reconstructed dynamically: the entry PC plus every PC that is
executed immediately after a control-transfer instruction is a block leader.
The tool reports per-block instructions, dynamic execution count and (when a
matching JSON report is supplied) cycles and the stall breakdown.

Examples:
  python3 tools/blocks.py --trace out/matmul.trace --json results/matmul_before.json
"""
from __future__ import annotations

import argparse
import json
import sys
from collections import OrderedDict

CONTROL = {"beq", "bne", "blt", "bge", "bltu", "bgeu", "jal", "jalr"}
STALL_KEYS = ["load_use", "muldiv", "icache_miss", "dcache_miss", "branch_mispredict",
              "redirect", "memory_busy"]


def parse_trace(path):
    """Return list of (pc, mnemonic) in execution order."""
    entries = []
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            # <seq> <pc:08x> <insn:08x> <mnemonic> <operands> | <tail>
            if len(parts) < 4:
                continue
            pc = int(parts[1], 16)
            mnem = parts[3]
            entries.append((pc, mnem))
    return entries


def reconstruct(entries):
    if not entries:
        return []
    leaders = {entries[0][0]}
    for i in range(len(entries) - 1):
        if entries[i][1] in CONTROL:
            leaders.add(entries[i + 1][0])
    blocks = OrderedDict()
    cur = None
    for pc, mnem in entries:
        if cur is None or pc in leaders:
            cur = pc
            blocks.setdefault(cur, {"start": cur, "executions": 0, "instructions": 0})
            blocks[cur]["executions"] += 1
        blocks[cur]["instructions"] += 1
    return list(blocks.values())


def merge_cycles(blocks, report):
    by_pc = {b["pc"].lower(): b for b in report.get("basic_blocks", [])}
    for b in blocks:
        key = "0x%08x" % b["start"]
        info = by_pc.get(key)
        if info:
            b["cycles"] = info["cycles"]
            b["stalls"] = info.get("stalls", {})
            b["dominant_stall"] = info.get("dominant_stall", "-")
        else:
            b["cycles"] = 0
            b["stalls"] = {}
            b["dominant_stall"] = "-"
    return blocks


def render(blocks, top):
    lines = [f"{'block':<12} {'execs':>8} {'insns':>10} {'cycles':>12} {'dominant stall':<17}",
             "-" * 64]
    for b in sorted(blocks, key=lambda x: x.get("cycles", 0), reverse=True)[:top]:
        lines.append(f"0x{b['start']:08x} {b['executions']:>8} {b['instructions']:>10} "
                     f"{b.get('cycles', 0):>12} {b.get('dominant_stall', '-'):<17}")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Basic-block view from a trace")
    ap.add_argument("--trace", required=True)
    ap.add_argument("--json", help="matching rvtune JSON report for cycle data")
    ap.add_argument("--top", type=int, default=20)
    ap.add_argument("--format", choices=["text", "md"], default="text")
    args = ap.parse_args(argv)

    blocks = reconstruct(parse_trace(args.trace))
    if args.json:
        with open(args.json) as f:
            blocks = merge_cycles(blocks, json.load(f))

    if args.format == "md":
        lines = ["| block | executions | instructions | cycles | dominant stall |",
                 "|---|---:|---:|---:|---|"]
        for b in sorted(blocks, key=lambda x: x.get("cycles", 0), reverse=True)[:args.top]:
            lines.append(f"| 0x{b['start']:08x} | {b['executions']} | {b['instructions']} "
                         f"| {b.get('cycles', 0)} | {b.get('dominant_stall', '-')} |")
        print("\n".join(lines))
    else:
        print(render(blocks, args.top))
    return 0


if __name__ == "__main__":
    sys.exit(main())
