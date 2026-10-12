    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0xfffffff9
    li x2, 3
    rem x3, x1, x2
    li x30, 0xffffffff
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 95
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
