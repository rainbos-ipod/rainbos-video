@ API 1.7 (ticket 0244). Disk mode's unmount loop 0xb03fc, at its entry `push {r4, lr}`: the only instruction that
@ runs once before the loop retries every millisecond while a file on the data volume is open (0240). The site holds
@ `b hook_unmount`, so lr is still the caller's; the stub calls core_unmount, replays the push and goes on at 0xb0400.

    .syntax unified
    .arm
    .section .text.hooks, "ax"

    .global hook_unmount
hook_unmount:
    stmfd   sp!, {r0-r3, r12, lr}
    mrs     r3, cpsr
    stmfd   sp!, {r3}
    bl      core_unmount
    ldmfd   sp!, {r3}
    msr     cpsr_f, r3
    ldmfd   sp!, {r0-r3, r12, lr}
    .global hook_unmount_displaced
hook_unmount_displaced:
    push    {r4, lr}
    ldr     pc, =0xb0400
    .ltorg
