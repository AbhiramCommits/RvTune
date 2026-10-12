# matmul_tuned.s -- 32x32 integer matrix multiply, i-k-j order.
#
# The "after" program for the tuning experiment.  Interchanging the two inner
# loops makes every B and C access contiguous, so the D-cache miss rate drops
# sharply.  A[i][k] is loop-invariant in the innermost loop.
    .equ N, 32
    .equ NN, 1024

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100
    call matmul_tuned
    la   t0, result
    sw   a0, 0(t0)
    li   a2, 0
    li   a7, 93
    ecall

    .globl matmul_tuned
    .type matmul_tuned, @function
matmul_tuned:
    # Initialise A[i] = i and B[i] = i.
    la   t0, A
    la   t1, B
    li   t2, 0
    li   t3, NN
.Linit:
    bge  t2, t3, .Lzero
    sw   t2, 0(t0)
    sw   t2, 0(t1)
    addi t0, t0, 4
    addi t1, t1, 4
    addi t2, t2, 1
    j    .Linit

.Lzero:
    # C = 0
    la   t0, C
    li   t2, 0
    li   t3, NN
.Lzloop:
    bge  t2, t3, .Lstart
    sw   x0, 0(t0)
    addi t0, t0, 4
    addi t2, t2, 1
    j    .Lzloop

.Lstart:
    li   s0, 0                # i
.Li:
    li   t0, N
    bge  s0, t0, .Lend
    li   s3, 0                # k
.Lk:
    li   t0, N
    bge  s3, t0, .Li_inc
    slli t1, s0, 5            # i * 32
    add  t1, t1, s3           # + k
    slli t1, t1, 2
    la   t2, A
    add  t1, t1, t2
    lw   s4, 0(t1)            # A[i][k]  (loop invariant in j loop)
    li   s1, 0                # j
.Lj:
    li   t0, N
    bge  s1, t0, .Lk_inc
    slli t4, s3, 5            # k * 32
    add  t4, t4, s1           # + j
    slli t4, t4, 2
    la   t5, B
    add  t4, t4, t5
    lw   t6, 0(t4)            # B[k][j]  (contiguous)
    mul  t6, s4, t6           # A[i][k] * B[k][j]
    slli t1, s0, 5
    add  t1, t1, s1
    slli t1, t1, 2
    la   t2, C
    add  t1, t1, t2
    lw   t3, 0(t1)            # C[i][j]
    add  t3, t3, t6
    sw   t3, 0(t1)
    addi s1, s1, 1
    j    .Lj
.Lk_inc:
    addi s3, s3, 1
    j    .Lk
.Li_inc:
    addi s0, s0, 1
    j    .Li
.Lend:
    la   t0, C
    lw   a0, 0(t0)
    ret

    .bss
    .align 4
A:
    .space 4096
B:
    .space 4096
C:
    .space 4096
    .align 4
    .globl result
    .type result, @object
result:
    .word 0
