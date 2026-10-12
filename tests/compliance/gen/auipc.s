    .text
    .globl _start
    .type _start, @function
_start:
    .Lauipc:
    auipc x2, 0
    la x31, .Lauipc
    li x3, 0
    beq x2, x31, .Lok
    li x3, 1
    .Lok:
    li x30, 0x00000000
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 43
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
