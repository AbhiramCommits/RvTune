import struct

import miniasm


def test_encoders_produce_known_words():
    # addi x1, x0, 1
    assert miniasm.enc_i(1, 0, 0, 1, 0x13) == 0x00100093
    # add x3, x1, x2
    assert miniasm.enc_r(0x00, 2, 1, 0, 3, 0x33) == 0x002081B3
    # lui x5, 0x12345
    assert miniasm.enc_u(0x12345, 5, 0x37) == 0x123452B7


def test_hi_lo_pair_reconstructs_value():
    for v in [0x12345678, 0xFFFFFFFF, 0x80000000, 93]:
        hi = miniasm.hi20(v)
        lo = miniasm.lo12(v)
        assert (hi << 12) + lo & 0xFFFFFFFF == v & 0xFFFFFFFF


def test_assemble_produces_elf32_riscv():
    src = """
    .text
    .globl _start
    .type _start, @function
_start:
    li a7, 93
    li a0, 0
    ecall
"""
    elf, linemap = miniasm.assemble(src, "test.s")
    assert elf[:4] == b"\x7fELF"
    assert elf[4] == 1  # ELFCLASS32
    assert elf[5] == 1  # little-endian
    e_machine = struct.unpack_from("<H", elf, 18)[0]
    assert e_machine == 243  # EM_RISCV
    assert len(linemap) == 3  # one entry per source statement (2x li, 1x ecall)
    # every linemap entry points at a file/line
    for addr, f, line in linemap:
        assert f == "test.s"
        assert line > 0


def test_assembler_rejects_unknown_instruction():
    import pytest

    with pytest.raises(miniasm.AsmError):
        miniasm.assemble("    .text\n_start:\n    bogus x1, x2, x3\n", "t.s")


def test_alignment_holds_for_the_address_not_only_within_the_section():
    asm = miniasm.Assembler("t.s")
    asm.parse("    .text\n_start:\n    nop\n    .bss\n    .align 6\nbuffer:\n    .space 4\n")
    asm.layout()
    assert asm.abs_addr("buffer") % 64 == 0


def test_li_uses_as_few_instructions_as_gnu_as():
    asm = miniasm.Assembler("t.s")
    assert [len(asm.expand_li(5, v)) for v in ("0", "2047", "-2048", "0xffffffff", "2048", "0x12000")] \
        == [1, 1, 1, 1, 2, 1]
