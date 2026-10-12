# matmul.s -- 32x32 integer matrix multiply, i-j-k order (cache-unfriendly).
#
# This is the "before" program for the tuning experiment: the inner loop walks
# B column-wise, so every B access is a separate cache line.
    .equ N, 32
    .equ NN, 1024

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100
    call matmul
    la   t0, result
    sw   a0, 0(t0)
    li   a2, 0
    li   a7, 93
    ecall

    .globl matmul
    .type matmul, @function
matmul:
    # Initialise A[i] = i and B[i] = i.
    la   t0, A
    la   t1, B
    li   t2, 0
    li   t3, NN
.Linit:
    bge  t2, t3, .Lstart
    sw   t2, 0(t0)
    sw   t2, 0(t1)
    addi t0, t0, 4
    addi t1, t1, 4
    addi t2, t2, 1
    j    .Linit

.Lstart:
    li   s0, 0                # i
.Li:
    li   t0, N
    bge  s0, t0, .Lend
    li   s1, 0                # j
.Lj:
    li   t0, N
    bge  s1, t0, .Li_inc
    li   s2, 0                # sum
    li   s3, 0                # k
.Lk:
    li   t0, N
    bge  s3, t0, .Lk_end
    slli t1, s0, 5            # i * 32
    add  t1, t1, s3           # + k
    slli t1, t1, 2            # * 4
    la   t2, A
    add  t1, t1, t2
    lw   t3, 0(t1)            # A[i][k]
    slli t4, s3, 5            # k * 32
    add  t4, t4, s1           # + j
    slli t4, t4, 2            # * 4
    la   t5, B
    add  t4, t4, t5
    lw   t6, 0(t4)            # B[k][j]  (strided!)
    mul  t3, t3, t6
    add  s2, s2, t3
    addi s3, s3, 1
    j    .Lk
.Lk_end:
    slli t1, s0, 5
    add  t1, t1, s1
    slli t1, t1, 2
    la   t2, C
    add  t1, t1, t2
    sw   s2, 0(t1)
    addi s1, s1, 1
    j    .Lj
.Li_inc:
    addi s0, s0, 1
    j    .Li
.Lend:
    la   t0, C
    lw   a0, 0(t0)            # C[0][0]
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
