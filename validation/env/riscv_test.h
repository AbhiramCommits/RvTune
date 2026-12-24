// The environment that riscv-tests expects, without control registers: rv-tune has only the
// user-level instructions. The tests themselves are used unchanged.
#ifndef RVTUNE_RISCV_TEST_H
#define RVTUNE_RISCV_TEST_H

#define TESTNUM gp
#define RVTEST_RV32U
#define RVTEST_RV64U
#define RVTEST_CODE_BEGIN .section .text.init; .globl _start; _start: li TESTNUM, 0;
#define RVTEST_CODE_END
#define RVTEST_END(value) li t0, value; la t1, tohost; sw t0, 0(t1); 1 : j 1b;
#define RVTEST_PASS RVTEST_END(1)
#define RVTEST_FAIL slli t0, TESTNUM, 1; ori t0, t0, 1; la t1, tohost; sw t0, 0(t1); 1 : j 1b;
#define EXTRA_DATA
#ifdef IBEX  // there, tohost is a device at a fixed address
#define TOHOST
#else
#define TOHOST                                                  \
  .pushsection .tohost, "aw", @progbits;                        \
  .align 6; .globl tohost; tohost : .dword 0;                   \
  .align 6; .globl fromhost; fromhost : .dword 0;               \
  .popsection;
#endif
#define RVTEST_DATA_BEGIN EXTRA_DATA TOHOST .align 4; .globl begin_signature; begin_signature:
#define RVTEST_DATA_END .align 4; .globl end_signature; end_signature:

#endif
