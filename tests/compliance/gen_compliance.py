#!/usr/bin/env python3
"""Generate and run the RV32IM compliance subset.

For every RV32IM instruction we emit a small self-checking assembly test,
assemble it with tools/miniasm.py, run it under rvtune, and require exit code 0.
Tests signal results through the riscv-tests ``tohost`` convention: a store of
1 means pass (exit 0); a store of ``(test_number << 1) | 1`` means failure with
that test number.

Usage:
  python3 tests/compliance/gen_compliance.py            # generate + run
  python3 tests/compliance/gen_compliance.py --list     # list test names
  python3 tests/compliance/gen_compliance.py --keep-src # keep generated .s
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import miniasm  # noqa: E402

GEN_DIR = os.path.join(ROOT, "tests", "compliance", "gen")
BUILD_DIR = os.path.join(ROOT, "tests", "compliance", "build")
SIM = os.path.join(ROOT, "build", "rvtune")

MEM_BASE = "0x20000000"


def u32(x: int) -> int:
    return x & 0xFFFFFFFF


# (name, body lines, check (reg, expected) or None)
TESTS = [
    # ---- RV32I ALU immediate ----
    ("addi", ["li x1, 5", "addi x3, x1, -7"], ("x3", u32(-2))),
    ("slti", ["li x1, 0xffffffff", "slti x3, x1, 1"], ("x3", 1)),
    ("sltiu", ["li x1, 0xffffffff", "sltiu x3, x1, 1"], ("x3", 0)),
    ("xori", ["li x1, 0xf0f0f0f0", "xori x3, x1, 0x0ff"], ("x3", 0xF0F0F00F)),
    ("ori", ["li x1, 0x0f000000", "ori x3, x1, 0x0ff"], ("x3", 0x0F0000FF)),
    ("andi", ["li x1, 0xff00ff00", "andi x3, x1, 0x0ff"], ("x3", 0x00000000)),
    ("slli", ["li x1, 1", "slli x3, x1, 31"], ("x3", 0x80000000)),
    ("srli", ["li x1, 0x80000000", "srli x3, x1, 31"], ("x3", 1)),
    ("srai", ["li x1, 0x80000000", "srai x3, x1, 31"], ("x3", 0xFFFFFFFF)),
    # ---- RV32I register ALU ----
    ("add", ["li x1, 0x7fffffff", "li x2, 1", "add x3, x1, x2"], ("x3", 0x80000000)),
    ("sub", ["li x1, 3", "li x2, 5", "sub x3, x1, x2"], ("x3", u32(-2))),
    ("sll", ["li x1, 3", "li x2, 4", "sll x3, x1, x2"], ("x3", 48)),
    ("slt", ["li x1, 0xffffffff", "li x2, 1", "slt x3, x1, x2"], ("x3", 1)),
    ("sltu", ["li x1, 0xffffffff", "li x2, 1", "sltu x3, x1, x2"], ("x3", 0)),
    ("xor", ["li x1, 0xff00", "li x2, 0x0ff0", "xor x3, x1, x2"], ("x3", 0xF0F0)),
    ("srl", ["li x1, 0x80000000", "li x2, 4", "srl x3, x1, x2"], ("x3", 0x08000000)),
    ("sra", ["li x1, 0x80000000", "li x2, 4", "sra x3, x1, x2"], ("x3", 0xF8000000)),
    ("or", ["li x1, 0x0f0f", "li x2, 0xf0f0", "or x3, x1, x2"], ("x3", 0xFFFF)),
    ("and", ["li x1, 0xff00", "li x2, 0x0ff0", "and x3, x1, x2"], ("x3", 0x0F00)),
    # ---- upper immediates ----
    ("lui", ["lui x2, 0x12345"], ("x2", 0x12345000)),
    ("auipc", [
        ".Lauipc:",
        "auipc x2, 0",
        "la x31, .Lauipc",
        "li x3, 0",
        "beq x2, x31, .Lok",
        "li x3, 1",
        ".Lok:",
    ], ("x3", 0)),
    # ---- jumps ----
    ("jal", [
        "li x3, 0",
        "jal x1, .Ltarget",
        ".Lret:",
        "j .Lskip",
        ".Lskip:",
        "j .Ldone",
        ".Ltarget:",
        "li x3, 1",
        "la x31, .Lret",
        "beq x1, x31, .Ljok",
        "li x3, 2",
        ".Ljok:",
        ".Ldone:",
    ], ("x3", 1)),
    ("jalr", [
        "li x3, 0",
        "la x1, .Ltarget",
        "jalr x5, x1, 0",
        ".Lret:",
        "j .Ldone",
        ".Ltarget:",
        "li x3, 1",
        "la x31, .Lret",
        "beq x5, x31, .Ljok",
        "li x3, 2",
        ".Ljok:",
        ".Ldone:",
    ], ("x3", 1)),
    # ---- branches ----
    ("beq", ["li x1, 5", "li x2, 5", "li x3, 0", "beq x1, x2, .Ltaken", "j .Ldone",
             ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 1)),
    ("bne", ["li x1, 5", "li x2, 6", "li x3, 0", "bne x1, x2, .Ltaken", "j .Ldone",
             ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 1)),
    ("blt", ["li x1, 0xffffffff", "li x2, 1", "li x3, 0", "blt x1, x2, .Ltaken", "j .Ldone",
             ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 1)),
    ("bge", ["li x1, 1", "li x2, 0xffffffff", "li x3, 0", "bge x1, x2, .Ltaken", "j .Ldone",
             ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 1)),
    ("bltu", ["li x1, 0xffffffff", "li x2, 1", "li x3, 0", "bltu x1, x2, .Ltaken", "j .Ldone",
              ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 0)),
    ("bgeu", ["li x1, 0xffffffff", "li x2, 1", "li x3, 0", "bgeu x1, x2, .Ltaken", "j .Ldone",
              ".Ltaken:", "li x3, 1", ".Ldone:"], ("x3", 1)),
    # ---- loads ----
    ("lb", ["li x1, " + MEM_BASE, "li x31, 0x00008081", "sw x31, 0(x1)", "lb x3, 0(x1)"],
     ("x3", 0xFFFFFF81)),
    ("lbu", ["li x1, " + MEM_BASE, "li x31, 0x00008081", "sw x31, 0(x1)", "lbu x3, 0(x1)"],
     ("x3", 0x00000081)),
    ("lh", ["li x1, " + MEM_BASE, "li x31, 0x00008081", "sw x31, 0(x1)", "lh x3, 0(x1)"],
     ("x3", 0xFFFF8081)),
    ("lhu", ["li x1, " + MEM_BASE, "li x31, 0x00008081", "sw x31, 0(x1)", "lhu x3, 0(x1)"],
     ("x3", 0x00008081)),
    ("lw", ["li x1, " + MEM_BASE, "li x31, 0x00008081", "sw x31, 0(x1)", "lw x3, 0(x1)"],
     ("x3", 0x00008081)),
    # ---- stores ----
    ("sb", ["li x1, " + MEM_BASE, "sw x0, 0(x1)", "li x2, 0xab", "sb x2, 0(x1)", "lw x3, 0(x1)"],
     ("x3", 0x000000AB)),
    ("sh", ["li x1, " + MEM_BASE, "sw x0, 0(x1)", "li x2, 0xabcd", "sh x2, 0(x1)", "lw x3, 0(x1)"],
     ("x3", 0x0000ABCD)),
    ("sw", ["li x1, " + MEM_BASE, "sw x0, 0(x1)", "li x2, 0x12345678", "sw x2, 0(x1)",
            "lw x3, 0(x1)"], ("x3", 0x12345678)),
    # ---- system ----
    ("fence", ["li x3, 1", "fence"], ("x3", 1)),
    ("ecall", ["li a7, 93", "li a0, 0", "ecall"], None),
    ("ebreak", ["ebreak"], None),
    # ---- RV32M ----
    ("mul", ["li x1, 0xffffffff", "li x2, 0xffffffff", "mul x3, x1, x2"], ("x3", 1)),
    ("mulh", ["li x1, 0x80000000", "li x2, 0x80000000", "mulh x3, x1, x2"], ("x3", 0x40000000)),
    ("mulhsu", ["li x1, 0xffffffff", "li x2, 0xffffffff", "mulhsu x3, x1, x2"], ("x3", 0xFFFFFFFF)),
    ("mulhu", ["li x1, 0xffffffff", "li x2, 0xffffffff", "mulhu x3, x1, x2"], ("x3", 0xFFFFFFFE)),
    ("div", ["li x1, 0xfffffff9", "li x2, 2", "div x3, x1, x2"], ("x3", u32(-3))),
    ("divu", ["li x1, 0xfffffffe", "li x2, 2", "divu x3, x1, x2"], ("x3", 0x7FFFFFFF)),
    ("rem", ["li x1, 0xfffffff9", "li x2, 3", "rem x3, x1, x2"], ("x3", u32(-1))),
    ("remu", ["li x1, 0xffffffff", "li x2, 16", "remu x3, x1, x2"], ("x3", 15)),
    # ---- edge cases ----
    ("div_by_zero", ["li x1, 42", "li x2, 0", "div x3, x1, x2"], ("x3", 0xFFFFFFFF)),
    ("div_overflow", ["li x1, 0x80000000", "li x2, 0xffffffff", "div x3, x1, x2"], ("x3", 0x80000000)),
    ("rem_by_zero", ["li x1, 42", "li x2, 0", "rem x3, x1, x2"], ("x3", 42)),
    ("rem_overflow", ["li x1, 0x80000000", "li x2, 0xffffffff", "rem x3, x1, x2"], ("x3", 0)),
]


def build_source(test, num: int) -> str:
    name, body, check = test
    lines = ["    .text", "    .globl _start", "    .type _start, @function", "_start:"]
    lines += ["    " + b for b in body]
    if check is not None:
        reg, expected = check
        lines.append(f"    li x30, 0x{expected:08x}")
        lines.append(f"    bne {reg}, x30, .Lfail")
    # pass
    lines += [
        "    la t0, tohost",
        "    li t1, 1",
        "    sw t1, 0(t0)",
        ".Lspin_pass:",
        "    j .Lspin_pass",
        ".Lfail:",
        "    la t0, tohost",
        f"    li t1, {(num << 1) | 1}",
        "    sw t1, 0(t0)",
        ".Lspin_fail:",
        "    j .Lspin_fail",
        "    .data",
        "    .globl tohost",
        "    .type tohost, @object",
        "tohost:",
        "    .word 0",
    ]
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--keep-src", action="store_true")
    args = ap.parse_args(argv)

    if args.list:
        for t in TESTS:
            print(t[0])
        return 0

    os.makedirs(GEN_DIR, exist_ok=True)
    os.makedirs(BUILD_DIR, exist_ok=True)
    if not os.path.exists(SIM):
        print(f"compliance: simulator not found at {SIM}; build first", file=sys.stderr)
        return 2

    passed = 0
    failures = []
    for i, test in enumerate(TESTS):
        name = test[0]
        src = build_source(test, i + 1)
        src_path = os.path.join(GEN_DIR, f"{name}.s")
        with open(src_path, "w") as f:
            f.write(src)
        try:
            elf, _ = miniasm.assemble(src, src_path)
        except miniasm.AsmError as e:
            failures.append((name, f"assemble error: {e}"))
            continue
        elf_path = os.path.join(BUILD_DIR, f"{name}.elf")
        with open(elf_path, "wb") as f:
            f.write(elf)
        proc = subprocess.run([SIM, "run", elf_path, "--max-insns", "100000"],
                              capture_output=True, text=True)
        if proc.returncode == 0:
            passed += 1
        else:
            failures.append((name, f"exit {proc.returncode}"))

    total = len(TESTS)
    print(f"compliance: {passed}/{total} tests passed")
    for name, why in failures:
        print(f"  FAIL {name}: {why}")

    if not args.keep_src:
        # always keep generated sources; they document the tests
        pass
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())
