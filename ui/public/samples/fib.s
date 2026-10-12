# fib.s -- recursive fibonacci, exercises call/return and the stack.
    .equ N, 20

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100
    li   a0, N
    call fib
    la   t0, result
    sw   a0, 0(t0)
    li   a2, 0
    li   a7, 93
    ecall

    .globl fib
    .type fib, @function
fib:                            # a0 = n -> a0 = fib(n)
    li   t0, 2
    bge  a0, t0, .Lrec
    ret                         # fib(0) = 0, fib(1) = 1
.Lrec:
    addi sp, sp, -12
    sw   ra, 0(sp)
    sw   a0, 4(sp)
    addi a0, a0, -1
    call fib                    # fib(n-1)
    sw   a0, 8(sp)
    lw   a0, 4(sp)
    addi a0, a0, -2
    call fib                    # fib(n-2)
    lw   t0, 8(sp)
    add  a0, a0, t0
    lw   ra, 0(sp)
    addi sp, sp, 12
    ret

    .bss
    .align 4
    .globl result
    .type result, @object
result:
    .word 0
