    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0x20000000
    sw x0, 0(x1)
    li x2, 0x12345678
    sw x2, 0(x1)
    lw x3, 0(x1)
    li x30, 0x12345678
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 75
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
