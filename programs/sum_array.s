# sum_array.s -- sum 4096 integers initialised in a loop.
#
# Result written to the global `result` symbol. Exits via the rv-tune
# convention: a7 = 93 (exit), a0 = exit code.
    .equ N, 4096

    .text
    .globl _start
    .type _start, @function
_start:
    lui  sp, 0x100            # sp = 0x00100000 (top of the 64 KiB stack region)
    call sum_array
    la   t0, result
    sw   a0, 0(t0)
    li   a0, 0
    li   a7, 93
    ecall

    .globl sum_array
    .type sum_array, @function
sum_array:
    la   t0, array            # t0 = &array
    li   t1, 0                # i = 0
    li   t2, N
    li   t3, 0                # value = 0
.Linit:
    bge  t1, t2, .Lscan
    sw   t3, 0(t0)
    addi t0, t0, 4
    addi t1, t1, 1
    addi t3, t3, 1
    j    .Linit

.Lscan:
    la   t0, array            # t0 = &array
    li   t1, 0                # i = 0
    li   a0, 0                # sum = 0
.Lloop:
    bge  t1, t2, .Ldone
    lw   t4, 0(t0)
    add  a0, a0, t4
    addi t0, t0, 4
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
