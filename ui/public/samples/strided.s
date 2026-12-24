# strided.s -- strided memory walk with a compile-time stride constant.
#
# STRIDE is expressed in words (64 words = 256 bytes).  Walking 64 elements
# spaced 256 bytes apart touches 64 distinct cache lines, so this program is
# D-cache-miss dominated.
    .equ N, 4096
    .equ STRIDE, 64           # words

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100
    call strided
    la   t0, result
    sw   a0, 0(t0)
    li   a0, 0
    li   a7, 93
    ecall

    .globl strided
    .type strided, @function
strided:
    # array[i] = i
    la   t0, array
    li   t1, 0
    li   t2, N
.Linit:
    bge  t1, t2, .Lwalk
    sw   t1, 0(t0)
    addi t0, t0, 4
    addi t1, t1, 1
    j    .Linit

.Lwalk:
    la   t0, array
    li   t1, 0                # i
    li   t2, 64               # iterations = N / STRIDE
    li   a0, 0                # sum
.Lloop:
    bge  t1, t2, .Ldone
    slli t3, t1, 6            # * 64  (STRIDE in words)
    slli t3, t3, 2            # * 4   (byte address)
    add  t3, t3, t0
    lw   t4, 0(t3)
    add  a0, a0, t4
    addi t1, t1, 1
    j    .Lloop
.Ldone:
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
