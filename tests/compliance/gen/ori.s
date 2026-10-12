    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0x0f000000
    ori x3, x1, 0x0ff
    li x30, 0x0f0000ff
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 11
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
