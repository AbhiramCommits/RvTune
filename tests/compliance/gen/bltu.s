    .text
    .globl _start
    .type _start, @function
_start:
    li x1, 0xffffffff
    li x2, 1
    li x3, 0
    bltu x1, x2, .Ltaken
    j .Ldone
    .Ltaken:
    li x3, 1
    .Ldone:
    li x30, 0x00000000
    bne x3, x30, .Lfail
    la t0, tohost
    li t1, 1
    sw t1, 0(t0)
.Lspin_pass:
    j .Lspin_pass
.Lfail:
    la t0, tohost
    li t1, 57
    sw t1, 0(t0)
.Lspin_fail:
    j .Lspin_fail
    .data
    .globl tohost
    .type tohost, @object
tohost:
    .word 0
