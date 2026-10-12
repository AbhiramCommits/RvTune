    .text
    .globl _start
    .type _start, @function
_start:
    li a7, 93
    li a2, 0
    ecall
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 79
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
