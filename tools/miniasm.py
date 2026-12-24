#!/usr/bin/env python3
"""miniasm -- a tiny RV32IM assembler and ELF32 emitter.

This exists because rv-tune must build and pass its tests on machines without a
RISC-V toolchain.  It assembles a deliberately small, GNU-like subset of RV32IM
assembly into a 32-bit little-endian RISC-V ELF executable, and optionally emits
an ``addr,file,line`` CSV line map for source attribution.

It is *not* a general assembler.  It supports exactly what the bundled test
programs and compliance tests need:

  sections    .text .rodata .data .bss
  directives  .globl/.global .type .size .align .balign .word .half .byte
              .space .string .asciz .ascii .equ .set
  instructions  full RV32I + RV32M, plus common pseudo-instructions
  expressions   integer literals (dec/hex/bin/char), labels, +/-, %hi, %lo

Memory image layout (static, non-PIE):

  content (text+rodata+data)  vaddr 0x00010000 .. , file offset 0x1000
  stack region                vaddr 0x000F0000 .. 0x00100000 (64 KiB, zero-fill)

Usage:
  python3 tools/miniasm.py input.s -o out.elf [--linemap out.csv]
"""
from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

# ---------------------------------------------------------------------------
# Layout constants (must match the values documented in programs/*.s)
# ---------------------------------------------------------------------------
IMAGE_VADDR = 0x00010000
IMAGE_FILE_OFF = 0x1000
STACK_BASE = 0x000F0000
STACK_SIZE = 0x00010000
STACK_TOP = STACK_BASE + STACK_SIZE

ELF_HEADER_SIZE = 52
PHDR_SIZE = 32
SHDR_SIZE = 40

# ---------------------------------------------------------------------------
# Registers
# ---------------------------------------------------------------------------
ABI = {
    "zero": 0, "ra": 1, "sp": 2, "gp": 3, "tp": 4,
    "t0": 5, "t1": 6, "t2": 7,
    "s0": 8, "fp": 8, "s1": 9,
    "a0": 10, "a1": 11, "a2": 12, "a3": 13,
    "a4": 14, "a5": 15, "a6": 16, "a7": 17,
    "s2": 18, "s3": 19, "s4": 20, "s5": 21, "s6": 22, "s7": 23,
    "s8": 24, "s9": 25, "s10": 26, "s11": 27,
    "t3": 28, "t4": 29, "t5": 30, "t6": 31,
}
for _i in range(32):
    ABI.setdefault(f"x{_i}", _i)


class AsmError(Exception):
    pass


def reg(name: str) -> int:
    name = name.strip()
    if name in ABI:
        return ABI[name]
    raise AsmError(f"unknown register '{name}'")


# ---------------------------------------------------------------------------
# Encoders
# ---------------------------------------------------------------------------
def _u32(x: int) -> int:
    return x & 0xFFFFFFFF


def enc_r(funct7: int, rs2: int, rs1: int, funct3: int, rd: int, opcode: int) -> int:
    return ((funct7 & 0x7F) << 25) | ((rs2 & 0x1F) << 20) | ((rs1 & 0x1F) << 15) | \
           ((funct3 & 0x7) << 12) | ((rd & 0x1F) << 7) | (opcode & 0x7F)


def enc_i(imm: int, rs1: int, funct3: int, rd: int, opcode: int) -> int:
    return ((imm & 0xFFF) << 20) | ((rs1 & 0x1F) << 15) | ((funct3 & 0x7) << 12) | \
           ((rd & 0x1F) << 7) | (opcode & 0x7F)


def enc_s(imm: int, rs2: int, rs1: int, funct3: int, opcode: int) -> int:
    imm &= 0xFFF
    return (((imm >> 5) & 0x7F) << 25) | ((rs2 & 0x1F) << 20) | ((rs1 & 0x1F) << 15) | \
           ((funct3 & 0x7) << 12) | ((imm & 0x1F) << 7) | (opcode & 0x7F)


def enc_b(imm: int, rs2: int, rs1: int, funct3: int, opcode: int) -> int:
    imm &= 0x1FFF
    b12 = (imm >> 12) & 1
    b11 = (imm >> 11) & 1
    b10_5 = (imm >> 5) & 0x3F
    b4_1 = (imm >> 1) & 0xF
    return (b12 << 31) | (b10_5 << 25) | ((rs2 & 0x1F) << 20) | ((rs1 & 0x1F) << 15) | \
           ((funct3 & 0x7) << 12) | (b4_1 << 8) | (b11 << 7) | (opcode & 0x7F)


def enc_u(imm: int, rd: int, opcode: int) -> int:
    # For LUI/AUIPC the immediate operand is the value placed in bits 31:12.
    return ((imm & 0xFFFFF) << 12) | ((rd & 0x1F) << 7) | (opcode & 0x7F)


def enc_j(imm: int, rd: int, opcode: int) -> int:
    imm &= 0x1FFFFF
    b20 = (imm >> 20) & 1
    b10_1 = (imm >> 1) & 0x3FF
    b11 = (imm >> 11) & 1
    b19_12 = (imm >> 12) & 0xFF
    return (b20 << 31) | (b19_12 << 12) | (b11 << 20) | (b10_1 << 21) | \
           ((rd & 0x1F) << 7) | (opcode & 0x7F)


def hi20(x: int) -> int:
    return ((_u32(x) + 0x800) >> 12) & 0xFFFFF


def lo12(x: int) -> int:
    v = x & 0xFFF
    return v - 0x1000 if v & 0x800 else v


# ---------------------------------------------------------------------------
# Parsed program representation
# ---------------------------------------------------------------------------
@dataclass
class SourceLine:
    file: str
    line: int


@dataclass
class Item:
    kind: str                 # 'insn' | 'data' | 'label' | 'align' | 'space'
    section: str
    offset: int = 0
    size: int = 0
    src: Optional[SourceLine] = None
    # insn
    mnemonic: str = ""
    operands: List[str] = field(default_factory=list)
    # label
    name: str = ""
    # data
    width: int = 0
    values: List[object] = field(default_factory=list)   # expression strings
    fill: int = 0
    string_bytes: bytes = b""


SECTIONS = {"text": 0, "rodata": 1, "data": 2, "bss": 3}


class Assembler:
    def __init__(self, filename: str = "<input>"):
        self.filename = filename
        self.labels: Dict[str, Tuple[str, int]] = {}   # name -> (section, offset)
        self.consts: Dict[str, int] = {}
        self.globals: set = set()
        self.functions: set = set()
        self.items: List[Item] = []
        self.cur_section = "text"
        self.section_off = {"text": 0, "rodata": 0, "data": 0, "bss": 0}
        self.section_align = {"text": 4, "rodata": 8, "data": 8, "bss": 8}
        self._seen_nonlocal = False

    # -- expression evaluation ------------------------------------------------
    def eval_expr(self, expr: str, addr_for_label: Optional[Dict[str, int]] = None,
                  pc: Optional[int] = None) -> int:
        """Evaluate an expression to a 32-bit integer.

        ``addr_for_label`` maps label names to absolute addresses; if None,
        labels resolve to 0 (used for size estimation only).
        """
        expr = expr.strip()
        val, rest = self._eval_add(expr, addr_for_label, pc)
        if rest.strip():
            raise AsmError(f"trailing tokens in expression: '{expr}'")
        return val

    def _eval_add(self, expr: str, labels, pc) -> Tuple[int, str]:
        val, rest = self._eval_mul(expr, labels, pc)
        rest = rest.lstrip()
        while rest and rest[0] in "+-":
            op = rest[0]
            rhs, rest = self._eval_mul(rest[1:], labels, pc)
            val = val + rhs if op == "+" else val - rhs
            rest = rest.lstrip()
        return val, rest

    def _eval_mul(self, expr: str, labels, pc) -> Tuple[int, str]:
        # We do not support multiplication of symbols; only unary +/- handled in _eval_atom.
        return self._eval_atom(expr, labels, pc)

    def _eval_atom(self, expr: str, labels, pc) -> Tuple[int, str]:
        expr = expr.lstrip()
        if not expr:
            raise AsmError("empty expression")
        if expr[0] == "(":
            depth = 0
            for i, ch in enumerate(expr):
                if ch == "(":
                    depth += 1
                elif ch == ")":
                    depth -= 1
                    if depth == 0:
                        inner = expr[1:i]
                        val = self.eval_expr(inner, labels, pc)
                        return val, expr[i + 1:]
            raise AsmError(f"unbalanced parentheses in '{expr}'")
        if expr[0] in "+-~":
            sign = -1 if expr[0] == "-" else 1
            val, rest = self._eval_atom(expr[1:], labels, pc)
            return sign * val, rest
        m = None
        import re
        m = re.match(r"(0[xX][0-9a-fA-F]+|0[bB][01]+|\d+)", expr)
        if m:
            text = m.group(1)
            return int(text, 0), expr[m.end():]
        m = re.match(r"'(\\?.)'", expr)
        if m:
            s = m.group(1)
            b = bytes(s, "utf-8").decode("unicode_escape")
            return ord(b[0]), expr[m.end():]
        m = re.match(r"%hi\(([^)]*)\)", expr)
        if m:
            v = self.eval_expr(m.group(1), labels, pc)
            return hi20(v), expr[m.end():]
        m = re.match(r"%lo\(([^)]*)\)", expr)
        if m:
            v = self.eval_expr(m.group(1), labels, pc)
            return lo12(v), expr[m.end():]
        m = re.match(r"[A-Za-z_.$][A-Za-z0-9_.$]*", expr)
        if m:
            name = m.group(0)
            rest = expr[m.end():]
            if name in self.consts:
                return self.consts[name], rest
            if labels is not None and name in labels:
                return labels[name], rest
            if labels is None:
                return 0, rest
            raise AsmError(f"undefined symbol '{name}'")
        raise AsmError(f"cannot parse expression at '{expr}'")

    # -- line handling --------------------------------------------------------
    def strip_comment(self, line: str) -> str:
        out = []
        i = 0
        in_str = False
        while i < len(line):
            ch = line[i]
            if ch == '"':
                in_str = not in_str
                out.append(ch)
            elif not in_str and ch == "#":
                break
            elif not in_str and line[i:i + 2] == "//":
                break
            else:
                out.append(ch)
            i += 1
        return "".join(out)

    def parse(self, text: str) -> None:
        for lineno, raw in enumerate(text.splitlines(), start=1):
            line = self.strip_comment(raw).strip()
            if not line:
                continue
            # split multiple statements separated by ';'
            statements = [s.strip() for s in line.split(";") if s.strip()]
            for stmt in statements:
                self.parse_statement(stmt, lineno)

    def parse_statement(self, stmt: str, lineno: int) -> None:
        src = SourceLine(self.filename, lineno)
        # label(s) at the start
        while True:
            import re
            m = re.match(r"^([A-Za-z_.$][A-Za-z0-9_.$]*):\s*(.*)$", stmt)
            if not m:
                break
            self.define_label(m.group(1), src)
            stmt = m.group(2).strip()
            if not stmt:
                return
        if stmt.startswith("."):
            self.parse_directive(stmt, src)
        else:
            self.add_insn(stmt, src)

    def define_label(self, name: str, src: SourceLine) -> None:
        if name in self.labels:
            raise AsmError(f"duplicate label '{name}'")
        self.labels[name] = (self.cur_section, self.section_off[self.cur_section])
        self.items.append(Item(kind="label", section=self.cur_section,
                               name=name, src=src))
        if not name.startswith(".L"):
            self._seen_nonlocal = True

    # -- directives -----------------------------------------------------------
    def parse_directive(self, stmt: str, src: SourceLine) -> None:
        parts = stmt.split(None, 1)
        name = parts[0].lower()
        arg = parts[1].strip() if len(parts) > 1 else ""

        if name in (".text", ".rodata", ".data", ".bss"):
            self.cur_section = name[1:]
            return
        if name == ".section":
            sec = arg.split(",")[0].strip().strip('"')
            key = sec.lstrip(".").split(".")[0]
            key = sec.lstrip(".")
            if key.startswith("text"):
                self.cur_section = "text"
            elif key.startswith("rodata"):
                self.cur_section = "rodata"
            elif key.startswith("data"):
                self.cur_section = "data"
            elif key.startswith("bss"):
                self.cur_section = "bss"
            else:
                raise AsmError(f"unsupported section '{sec}'")
            return
        if name in (".globl", ".global"):
            self.globals.add(arg.strip())
            return
        if name == ".type":
            bits = [x.strip() for x in arg.split(",")]
            sym = bits[0]
            kind = bits[1] if len(bits) > 1 else ""
            if kind in ("@function", "function", "%function"):
                self.functions.add(sym)
                self.globals.add(sym)
            return
        if name in (".size", ".file", ".ident", ".option", ".attribute"):
            return
        if name in (".equ", ".set"):
            bits = [x.strip() for x in arg.split(",")]
            if len(bits) != 2:
                raise AsmError(f"bad {name} directive: {stmt}")
            self.consts[bits[0]] = self.eval_expr(bits[1], None, None)
            return
        if name in (".align", ".p2align"):
            n = self.eval_expr(arg, None, None)
            self.add_align((1 << n) if name == ".p2align" else (1 << n), src)
            return
        if name == ".balign":
            n = self.eval_expr(arg, None, None)
            self.add_align(n, src)
            return
        if name == ".word":
            self.add_data(4, self.split_list(arg), src)
            return
        if name in (".half", ".short", ".2byte"):
            self.add_data(2, self.split_list(arg), src)
            return
        if name == ".byte":
            self.add_data(1, self.split_list(arg), src)
            return
        if name == ".space" or name == ".skip":
            bits = self.split_list(arg)
            n = self.eval_expr(bits[0], None, None)
            fill = 0
            if len(bits) > 1:
                fill = self.eval_expr(bits[1], None, None)
            self.add_space(n, fill, src)
            return
        if name in (".string", ".asciz"):
            self.add_string(arg, True, src)
            return
        if name == ".ascii":
            self.add_string(arg, False, src)
            return
        raise AsmError(f"unsupported directive '{name}'")

    def split_list(self, arg: str) -> List[str]:
        out, cur, depth, in_str = [], "", 0, False
        for ch in arg:
            if ch == '"':
                in_str = not in_str
                cur += ch
            elif in_str:
                cur += ch
            elif ch == "," and depth == 0:
                out.append(cur.strip())
                cur = ""
            else:
                if ch == "(":
                    depth += 1
                elif ch == ")":
                    depth -= 1
                cur += ch
        if cur.strip():
            out.append(cur.strip())
        return out

    def add_align(self, n: int, src: SourceLine) -> None:
        if n <= 0:
            return
        self.items.append(Item(kind="align", section=self.cur_section,
                               size=n, src=src))
        off = self.section_off[self.cur_section]
        self.section_off[self.cur_section] = (off + n - 1) & ~(n - 1)
        # The section itself must start at least as well aligned as its contents.
        self.section_align[self.cur_section] = max(n, self.section_align[self.cur_section])

    def add_data(self, width: int, values: List[str], src: SourceLine) -> None:
        self.items.append(Item(kind="data", section=self.cur_section,
                               size=width * len(values), width=width,
                               values=list(values), src=src))
        self.section_off[self.cur_section] += width * len(values)

    def add_space(self, n: int, fill: int, src: SourceLine) -> None:
        self.items.append(Item(kind="space", section=self.cur_section,
                               size=n, fill=fill, src=src))
        self.section_off[self.cur_section] += n

    def add_string(self, arg: str, nul: bool, src: SourceLine) -> None:
        # arg is one or more quoted strings
        import re
        chunks = re.findall(r'"((?:[^"\\]|\\.)*)"', arg)
        if not chunks:
            raise AsmError(f"bad string directive: {arg}")
        data = b""
        for c in chunks:
            data += bytes(c, "utf-8").decode("unicode_escape").encode("latin-1")
        if nul:
            data += b"\x00"
        self.items.append(Item(kind="data", section=self.cur_section,
                               size=len(data), width=1, string_bytes=data, src=src))
        self.section_off[self.cur_section] += len(data)

    # -- instructions ---------------------------------------------------------
    def add_insn(self, stmt: str, src: SourceLine) -> None:
        parts = stmt.split(None, 1)
        mnem = parts[0].lower()
        ops = []
        if len(parts) > 1:
            ops = self.split_list(parts[1])
        size = self.insn_size(mnem, ops)
        self.items.append(Item(kind="insn", section=self.cur_section, size=size,
                               mnemonic=mnem, operands=ops, src=src))
        self.section_off[self.cur_section] += size

    def insn_size(self, mnem: str, ops: List[str]) -> int:
        if mnem == "li":
            return 4 * len(self.expand_li(0, ops[1]))
        if mnem == "la":
            return 8   # auipc + addi
        if mnem in ("call", "tail"):
            return 4   # jal to symbol
        return 4

    def expand_li(self, rd: int, expr: str) -> List[int]:
        """The shortest sequence, as GNU as chooses it: addi, lui, or both."""
        v = _u32(self.eval_expr(expr))
        signed = v - (1 << 32) if v >> 31 else v
        if -2048 <= signed < 2048:
            return [enc_i(signed, 0, 0, rd, 0x13)]
        words = [enc_u(hi20(v), rd, 0x37)]
        if lo12(v):
            words.append(enc_i(lo12(v), rd, 0, rd, 0x13))
        return words

    # -- layout + emit --------------------------------------------------------
    def layout(self) -> None:
        text_size = self.section_off["text"]
        data_size = self.section_off["rodata"] + self.section_off["data"]
        # merge rodata directly before data
        self.section_base = {}
        self.section_base["text"] = IMAGE_VADDR
        self.section_base["rodata"] = align_up(IMAGE_VADDR + text_size, self.section_align["rodata"])
        self.section_base["data"] = align_up(
            self.section_base["rodata"] + self.section_off["rodata"], self.section_align["data"])
        data_end = self.section_base["data"] + self.section_off["data"]
        self.section_base["bss"] = align_up(data_end, self.section_align["bss"])
        bss_end = self.section_base["bss"] + self.section_off["bss"]
        self.filesz = data_end - IMAGE_VADDR
        self.memsz = bss_end - IMAGE_VADDR

    def abs_addr(self, name: str) -> int:
        if name in self.consts:
            return self.consts[name]
        sec, off = self.labels[name]
        return self.section_base[sec] + off

    def label_addrs(self) -> Dict[str, int]:
        out = {n: self.section_base[s] + o for n, (s, o) in self.labels.items()}
        out.update(self.consts)
        return out

    def assemble(self, labels: Dict[str, int]) -> Tuple[bytes, List[Tuple[int, str, int]]]:
        text = bytearray()
        rodata = bytearray()
        data = bytearray()
        bss = bytearray()
        linemap: List[Tuple[int, str, int]] = []
        bufs = {"text": text, "rodata": rodata, "data": data, "bss": bss}
        pos = {k: 0 for k in bufs}

        def pad_to(buf: bytearray, base: int, target_off: int) -> None:
            while len(buf) < target_off:
                buf.append(0)

        for item in self.items:
            buf = bufs[item.section]
            if item.kind == "label":
                continue
            if item.kind == "align":
                target = (len(buf) + item.size - 1) & ~(item.size - 1)
                pad_to(buf, 0, target)
                continue
            if item.kind == "space":
                buf.extend(bytes([item.fill & 0xFF]) * item.size)
                continue
            if item.kind == "data":
                if item.string_bytes:
                    buf.extend(item.string_bytes)
                else:
                    for v in item.values:
                        val = self.eval_expr(v, labels)
                        if item.width == 1:
                            buf.append(val & 0xFF)
                        elif item.width == 2:
                            buf.extend(struct.pack("<H", val & 0xFFFF))
                        else:
                            buf.extend(struct.pack("<I", _u32(val)))
                continue
            if item.kind == "insn":
                addr = self.section_base[item.section] + len(buf)
                words = self.assemble_insn(item.mnemonic, item.operands, labels, addr)
                for w in words:
                    buf.extend(struct.pack("<I", _u32(w)))
                if item.section == "text" and item.src is not None:
                    linemap.append((addr, item.src.file, item.src.line))
                continue

        # Pack content = text | padding | rodata | padding | data
        content = bytearray()
        content.extend(text)
        content.extend(b"\x00" * (self.section_base["rodata"] - IMAGE_VADDR - len(content)))
        content.extend(rodata)
        content.extend(b"\x00" * (self.section_base["data"] - IMAGE_VADDR - len(content)))
        content.extend(data)
        assert len(content) == self.filesz, (len(content), self.filesz)
        return bytes(content), linemap

    def assemble_insn(self, mnem: str, ops: List[str], labels: Dict[str, int],
                      addr: int) -> List[int]:
        def imm(expr: str) -> int:
            return self.eval_expr(expr, labels, addr)

        def branch_target(expr: str) -> int:
            return imm(expr) - addr

        import re
        # pseudo: load address / immediate
        if mnem == "li":
            return self.expand_li(reg(ops[0]), ops[1])
        if mnem == "la":
            rd = reg(ops[0])
            v = _u32(imm(ops[1]) - addr)
            return [enc_u(hi20(v), rd, 0x17), enc_i(lo12(v), rd, 0, rd, 0x13)]
        if mnem == "nop":
            return [enc_i(0, 0, 0, 0, 0x13)]
        if mnem == "mv":
            return [enc_i(0, reg(ops[1]), 0, reg(ops[0]), 0x13)]
        if mnem == "not":
            return [enc_i(-1, reg(ops[1]), 4, reg(ops[0]), 0x13)]
        if mnem == "neg":
            return [enc_r(0x20, reg(ops[1]), 0, 0, reg(ops[0]), 0x33)]
        if mnem == "seqz":
            return [enc_i(1, reg(ops[1]), 3, reg(ops[0]), 0x13)]
        if mnem == "snez":
            return [enc_r(0x00, reg(ops[1]), 0, 3, reg(ops[0]), 0x33)]
        if mnem == "sltz":
            return [enc_r(0x00, 0, reg(ops[1]), 2, reg(ops[0]), 0x33)]
        if mnem == "sgtz":
            return [enc_r(0x00, reg(ops[1]), 0, 2, reg(ops[0]), 0x33)]
        if mnem == "j":
            return [enc_j(branch_target(ops[0]), 0, 0x6F)]
        if mnem == "jr":
            return [enc_i(0, reg(ops[0]), 0, 0, 0x67)]
        if mnem == "ret":
            return [enc_i(0, 1, 0, 0, 0x67)]
        if mnem in ("call", "tail"):
            rd = 1 if mnem == "call" else 0
            return [enc_j(branch_target(ops[0]), rd, 0x6F)]
        # zero-compare branches
        zero_branch = {
            "beqz": (0, False), "bnez": (1, False),
            "blez": (5, True), "bgez": (5, False),
            "bltz": (4, False), "bgtz": (4, True),
        }
        if mnem in zero_branch:
            f3, swap = zero_branch[mnem]
            rs = reg(ops[0])
            off = branch_target(ops[1])
            if swap:
                return [enc_b(off, rs, 0, f3, 0x63)]
            return [enc_b(off, 0, rs, f3, 0x63)]
        # two-register swap branches
        swap_branch = {"bgt": 4, "ble": 5, "bgtu": 6, "bleu": 7}
        if mnem in swap_branch:
            rs = reg(ops[0]); rt = reg(ops[1])
            return [enc_b(branch_target(ops[2]), rs, rt, swap_branch[mnem], 0x63)]

        # R-type OP / OP-M
        rtype = {
            "add": (0x00, 0x33, 0), "sub": (0x20, 0x33, 0),
            "sll": (0x00, 0x33, 1), "slt": (0x00, 0x33, 2), "sltu": (0x00, 0x33, 3),
            "xor": (0x00, 0x33, 4), "srl": (0x00, 0x33, 5), "sra": (0x20, 0x33, 5),
            "or": (0x00, 0x33, 6), "and": (0x00, 0x33, 7),
            "mul": (0x01, 0x33, 0), "mulh": (0x01, 0x33, 1),
            "mulhsu": (0x01, 0x33, 2), "mulhu": (0x01, 0x33, 3),
            "div": (0x01, 0x33, 4), "divu": (0x01, 0x33, 5),
            "rem": (0x01, 0x33, 6), "remu": (0x01, 0x33, 7),
        }
        if mnem in rtype:
            f7, opc, f3 = rtype[mnem]
            return [enc_r(f7, reg(ops[2]), reg(ops[1]), f3, reg(ops[0]), opc)]
        # I-type ALU
        itype = {
            "addi": (0x13, 0), "slti": (0x13, 2), "sltiu": (0x13, 3),
            "xori": (0x13, 4), "ori": (0x13, 6), "andi": (0x13, 7),
        }
        if mnem in itype:
            opc, f3 = itype[mnem]
            return [enc_i(imm(ops[2]), reg(ops[1]), f3, reg(ops[0]), opc)]
        # shifts
        if mnem in ("slli", "srli", "srai"):
            f3 = {"slli": 1, "srli": 5, "srai": 5}[mnem]
            sh = imm(ops[2]) & 0x1F
            f7 = 0x20 if mnem == "srai" else 0x00
            return [enc_i((f7 << 5) | sh, reg(ops[1]), f3, reg(ops[0]), 0x13)]
        # loads
        loads = {"lb": 0, "lh": 1, "lw": 2, "lbu": 4, "lhu": 5}
        if mnem in loads:
            rd = reg(ops[0])
            off, base = self.parse_mem(ops[1])
            return [enc_i(imm(off) if off else 0, base, loads[mnem], rd, 0x03)]
        # stores
        stores = {"sb": 0, "sh": 1, "sw": 2}
        if mnem in stores:
            rs2 = reg(ops[0])
            off, base = self.parse_mem(ops[1])
            return [enc_s(imm(off) if off else 0, rs2, base, stores[mnem], 0x23)]
        # branches
        br = {"beq": 0, "bne": 1, "blt": 4, "bge": 5, "bltu": 6, "bgeu": 7}
        if mnem in br:
            return [enc_b(branch_target(ops[2]), reg(ops[1]), reg(ops[0]), br[mnem], 0x63)]
        # jal
        if mnem == "jal":
            if len(ops) == 1:
                return [enc_j(branch_target(ops[0]), 1, 0x6F)]
            return [enc_j(branch_target(ops[1]), reg(ops[0]), 0x6F)]
        if mnem == "jalr":
            if len(ops) == 1:
                return [enc_i(0, reg(ops[0]), 0, 1, 0x67)]
            if len(ops) == 2:
                # jalr rd, rs (offset 0)
                return [enc_i(0, reg(ops[1]), 0, reg(ops[0]), 0x67)]
            return [enc_i(imm(ops[2]), reg(ops[1]), 0, reg(ops[0]), 0x67)]
        if mnem == "lui":
            return [enc_u(imm(ops[1]), reg(ops[0]), 0x37)]
        if mnem == "auipc":
            return [enc_u(imm(ops[1]), reg(ops[0]), 0x17)]
        if mnem == "fence":
            return [0x0F | (0 << 12)]
        if mnem == "ecall":
            return [0x73]
        if mnem == "ebreak":
            return [0x00100073]
        raise AsmError(f"unsupported instruction '{mnem}'")

    def parse_mem(self, operand: str) -> Tuple[str, int]:
        operand = operand.strip()
        import re
        m = re.match(r"^(.*)\(([^)]*)\)$", operand)
        if not m:
            raise AsmError(f"expected offset(reg) in '{operand}'")
        off = m.group(1).strip() or "0"
        base = reg(m.group(2).strip())
        return off, base


def align_up(x: int, a: int) -> int:
    return (x + a - 1) & ~(a - 1)


# ---------------------------------------------------------------------------
# ELF writer
# ---------------------------------------------------------------------------
def build_elf(asm: Assembler, content: bytes) -> bytes:
    entry = asm.abs_addr(asm.entry_symbol) if asm.entry_symbol in asm.labels else IMAGE_VADDR
    # Layout: [ELF header][phdrs][pad to IMAGE_FILE_OFF][content][shdrs][shstrtab]
    phnum = 2
    phoff = ELF_HEADER_SIZE
    content_off = IMAGE_FILE_OFF
    content_off = align_up(content_off, 0x1000)
    shoff = align_up(content_off + len(content), 8)

    # Build section list
    # section 0: null
    sections = []  # (name, type, flags, addr, offset, size, link, info, addralign, entsize, data)

    def add(name, stype, flags, addr, off, size, link=0, info=0, align=1, entsize=0, data=b""):
        idx = len(sections)
        sections.append(dict(name=name, type=stype, flags=flags, addr=addr, off=off,
                             size=size, link=link, info=info, align=align,
                             entsize=entsize, data=data))
        return idx

    add("", 0, 0, 0, 0, 0)  # null

    text_off = content_off + 0
    ro_off = content_off + (asm.section_base["rodata"] - IMAGE_VADDR)
    data_off = content_off + (asm.section_base["data"] - IMAGE_VADDR)
    text_index = add(".text", 1, 0x6, asm.section_base["text"], text_off,
                     asm.section_off["text"], align=4)
    sec_index = {"text": text_index}
    if asm.section_off["rodata"]:
        sec_index["rodata"] = add(".rodata", 1, 0x2, asm.section_base["rodata"], ro_off,
                                  asm.section_off["rodata"], align=4)
    if asm.section_off["data"]:
        sec_index["data"] = add(".data", 1, 0x3, asm.section_base["data"], data_off,
                                asm.section_off["data"], align=4)
    if asm.section_off["bss"]:
        sec_index["bss"] = add(".bss", 8, 0x3, asm.section_base["bss"],
                               data_off + asm.section_off["data"],
                               asm.section_off["bss"], align=4)

    # Build .symtab + .strtab
    symtab_entries = [(0, 0, 0, 0, 0, 0)]  # null symbol
    strtab = bytearray(b"\x00")
    strtab_offsets = {"": 0}

    def str_off(s: str) -> int:
        if s in strtab_offsets:
            return strtab_offsets[s]
        off = len(strtab)
        strtab.extend(s.encode() + b"\x00")
        strtab_offsets[s] = off
        return off

    # determine function sizes (distance to next function symbol)
    func_names = [n for n in asm.labels if n in asm.functions]
    func_addrs = sorted((asm.abs_addr(n), n) for n in func_names)
    text_end = asm.section_base["text"] + asm.section_off["text"]

    for name, (sec, off) in asm.labels.items():
        if name.startswith(".L"):
            continue
        addr = asm.section_base[sec] + off
        if name in asm.functions:
            stype = 2  # FUNC
            size = 0
            for a, n2 in func_addrs:
                if n2 == name:
                    nxt = [aa for aa, _ in func_addrs if aa > addr]
                    size = (min(nxt) if nxt else text_end) - addr
                    break
        elif sec in ("text",):
            stype = 2
            size = 0
        else:
            stype = 1  # OBJECT
            size = 0
        bind = 1 if name in asm.globals else 0
        info = (bind << 4) | stype
        shndx = sec_index.get(sec, text_index)
        symtab_entries.append((str_off(name), addr, size, info, 0, shndx))

    symtab = bytearray()
    for (no, val, size, info, other, shndx) in symtab_entries:
        symtab.extend(struct.pack("<IIIBBH", no, val, size, info, other, shndx))

    # Section string table
    shstr = bytearray(b"\x00")
    shstr_off = {"": 0}

    def shstr_add(s: str) -> int:
        if s in shstr_off:
            return shstr_off[s]
        off = len(shstr)
        shstr.extend(s.encode() + b"\x00")
        shstr_off[s] = off
        return off

    # Place symtab/strtab/shstrtab after shdrs
    n_regular = len(sections)
    # indices: null, .text, [.rodata], [.data], [.bss], .symtab, .strtab, .shstrtab
    symtab_index = len(sections)
    strtab_index = symtab_index + 1
    shstr_index = symtab_index + 2

    # assign names to section header string table
    for s in sections:
        shstr_add(s["name"])
    shstr_add(".symtab")
    shstr_add(".strtab")
    shstr_add(".shstrtab")

    # compute file offsets for symtab/strtab after shdrs
    shdrs_size = SHDR_SIZE * (n_regular + 3)
    symtab_off = align_up(shoff + shdrs_size, 4)
    strtab_off = symtab_off + len(symtab)
    shstr_off_file = strtab_off + len(strtab)

    # Add symtab/strtab/shstrtab as sections
    add(".symtab", 2, 0, 0, symtab_off, len(symtab), link=strtab_index,
        info=1, align=4, entsize=16, data=bytes(symtab))
    add(".strtab", 3, 0, 0, strtab_off, len(strtab), align=1, data=bytes(strtab))
    add(".shstrtab", 3, 0, 0, shstr_off_file, len(shstr), align=1, data=bytes(shstr))

    # fix section name offsets
    name_offsets = [shstr_off[s["name"]] for s in sections]

    # Program headers: one PT_LOAD for content, one for stack
    phdrs = bytearray()
    # content segment
    phdrs.extend(struct.pack("<IIIIIIII",
                             1,                      # PT_LOAD
                             content_off,            # p_offset
                             IMAGE_VADDR,            # p_vaddr
                             IMAGE_VADDR,            # p_paddr
                             len(content),           # p_filesz
                             asm.memsz,              # p_memsz
                             7,                      # p_flags rwx
                             0x1000))                # p_align
    # stack segment (zero-initialised)
    phdrs.extend(struct.pack("<IIIIIIII",
                             1, 0, STACK_BASE, STACK_BASE, 0, STACK_SIZE, 6, 0x1000))

    # ELF header
    ehdr = bytearray(ELF_HEADER_SIZE)
    ehdr[0:4] = b"\x7fELF"
    ehdr[4] = 1  # ELFCLASS32
    ehdr[5] = 1  # ELFDATA2LSB
    ehdr[6] = 1  # EV_CURRENT
    ehdr[7] = 0
    struct.pack_into("<HHIIIIIHHHHHH", ehdr, 16,
                     2,            # e_type = ET_EXEC
                     243,          # e_machine = EM_RISCV
                     1,            # e_version
                     entry,        # e_entry
                     phoff,        # e_phoff
                     shoff,        # e_shoff
                     0,            # e_flags
                     ELF_HEADER_SIZE,
                     PHDR_SIZE,
                     phnum,
                     SHDR_SIZE,
                     len(sections),
                     shstr_index)

    out = bytearray()
    out.extend(ehdr)
    out.extend(phdrs)
    # pad to content_off
    out.extend(b"\x00" * (content_off - len(out)))
    out.extend(content)
    # pad to shoff
    out.extend(b"\x00" * (shoff - len(out)))
    # section headers
    for i, s in enumerate(sections):
        out.extend(struct.pack("<IIIIIIIIII",
                               name_offsets[i], s["type"], s["flags"], s["addr"],
                               s["off"], s["size"], s["link"], s["info"],
                               s["align"], s["entsize"]))
    out.extend(b"\x00" * (symtab_off - len(out)))
    out.extend(symtab)
    out.extend(strtab)
    out.extend(shstr)
    return bytes(out)


# ---------------------------------------------------------------------------
# Public API
# ---------------------------------------------------------------------------
def assemble(text: str, filename: str = "<input>", entry: str = "_start"):
    asm = Assembler(filename)
    asm.entry_symbol = entry
    asm.parse(text)
    asm.layout()
    labels = asm.label_addrs()
    content, linemap = asm.assemble(labels)
    elf = build_elf(asm, content)
    return elf, linemap


def assemble_file(in_path: str, out_path: str, linemap_path: Optional[str] = None) -> None:
    with open(in_path, "r") as f:
        text = f.read()
    elf, linemap = assemble(text, in_path)
    with open(out_path, "wb") as f:
        f.write(elf)
    if linemap_path:
        with open(linemap_path, "w") as f:
            for addr, file, line in linemap:
                f.write(f"0x{addr:08x},{file},{line}\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="miniasm: assemble RV32IM into ELF32")
    ap.add_argument("input", help="assembly source")
    ap.add_argument("-o", "--output", required=True, help="output ELF path")
    ap.add_argument("--linemap", help="write addr,file,line CSV here")
    args = ap.parse_args(argv)
    try:
        assemble_file(args.input, args.output, args.linemap)
    except AsmError as e:
        print(f"miniasm: error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
