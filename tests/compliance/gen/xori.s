    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0xf0f0f0f0
    xori x3, x1, 0x0ff
    li x30, 0xf0f0f00f
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 9
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
