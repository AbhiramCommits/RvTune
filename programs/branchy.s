# branchy.s -- data-dependent branches over a pseudo-random array.
#
# The array is filled with an LCG.  The scan branches on whether each element
# exceeds 0x80000000 (unsigned), giving a near-50% taken rate with no static
# correlation.  Both loops use a taken back-edge, so an always-not-taken
# predictor mispredicts every iteration while a 2-bit predictor learns it --
# which makes this program a clean branch-predictor experiment.
    .equ N, 4096

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100
    call branchy
    la   t0, result
    sw   a0, 0(t0)
    li   a0, 0
    li   a7, 93
    ecall

    .globl branchy
    .type branchy, @function
branchy:
    # Fill array with an LCG: x = x * 1103515245 + 12345
    la   t0, array
    li   t1, 0                # i
    li   t2, N
    li   t3, 1                # seed
.Linit:
    li   t4, 1103515245
    mul  t3, t3, t4
    li   t4, 12345
    add  t3, t3, t4
    sw   t3, 0(t0)
    addi t0, t0, 4
    addi t1, t1, 1
    blt  t1, t2, .Linit       # taken back-edge (N-1 times)

    la   t0, array
    li   t1, 0
    li   a0, 0                # count
    li   t5, 0x80000000
.Lloop:
    lw   t4, 0(t0)
    bltu t4, t5, .Lskip       # ~50% taken, unpredictable
    addi a0, a0, 1
.Lskip:
    addi t0, t0, 4
    addi t1, t1, 1
    blt  t1, t2, .Lloop       # taken back-edge (N-1 times)
    ret

    .bss
    .align 4
array:
    .space 16384
    .align 4
    .globl result
    .type result, @object
result:
    .word 0
