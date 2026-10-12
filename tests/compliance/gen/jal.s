    .text
    .globl _start
    .type _start, @function
_start:
    li x3, 0
    jal x1, .Ltarget
    .Lret:
    j .Lskip
    .Lskip:
    j .Ldone
    .Ltarget:
    li x3, 1
    la x31, .Lret
    beq x1, x31, .Ljok
    li x3, 2
    .Ljok:
    .Ldone:
    li x30, 0x00000001
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 45
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
