    .section .init, "ax"
    .globl _start
    .option norvc
_start:
    j reset
    .option rvc
    .section .text.reset, "ax"
reset:
    csrci mstatus, 8            # interrupts off (bootloader may leave them on)
    .option push
    .option norelax
    la gp, __global_pointer$
    .option pop
    la sp, _estack
    la t0, trap
    csrw mtvec, t0
    la a0, _sidata
    la a1, _sdata
    la a2, _edata
1:  bgeu a1, a2, 2f
    lw t0, 0(a0)
    sw t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    j 1b
2:  la a0, _sbss
    la a1, _ebss
3:  bgeu a0, a1, 4f
    sw zero, 0(a0)
    addi a0, a0, 4
    j 3b
4:  call main
    .balign 4
trap:
    j trap
