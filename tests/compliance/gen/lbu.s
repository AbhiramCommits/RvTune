    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0x20000000
    li x31, 0x00008081
    sw x31, 0(x1)
    lbu x3, 0(x1)
    li x30, 0x00000081
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 63
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
