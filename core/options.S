@ API 1.8, Options (ticket 0244). Apple's add to On-The-Go, 0xadbb8 (browser, row), at its entry `push {r4, lr}`.
@ The site holds `b hook_hold`, so lr is still the caller's. core_hold opens Options when an extension's option
@ applies to the row and returns nonzero; the stub then returns -0x29 as 0xcd494 does when On-The-Go is not valid,
@ so the caller 0x1eb5a4 does not flash the row. Otherwise it replays the push and Apple's add runs from 0xadbbc.

    .syntax unified
    .arm
    .section .text.hooks, "ax"

    .global hook_hold
hook_hold:
    stmfd   sp!, {r0-r3, r12, lr}
    mov     r0, sp
    bl      core_hold
    cmp     r0, #0
    ldmfd   sp!, {r0-r3, r12, lr}
    mvnne   r0, #0x28
    movne   pc, lr
    .global hook_hold_displaced
hook_hold_displaced:
    push    {r4, lr}
    ldr     pc, =0xadbbc
    .ltorg
