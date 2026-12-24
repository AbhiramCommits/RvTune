# Start-up code for Spike, Ibex and rv-tune alike. Ibex starts at 0x100080.
  .section .vectors, "ax"
  .org 0x80
  .globl _start
_start:
  la   sp, _stack_top
  .option push
  .option norelax  # gp cannot be found relative to itself
  la   gp, __global_pointer$
  .option pop
  la   t0, _bss_start
  la   t1, _bss_end
1:
  bgeu t0, t1, 2f
  sw   zero, 0(t0)
  addi t0, t0, 4
  j    1b
2:
  li   a0, 0
  li   a1, 0
  call main
  # All three simulators stop when 1 is written to tohost; 3 also reports a failure.
  snez a0, a0
  slli a0, a0, 1
  ori  a0, a0, 1
  la   t0, tohost
  sw   a0, 0(t0)
3:
  j    3b
