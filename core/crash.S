@ The exception entries (ticket 0098). build.py points Apple's vectors for the undefined instruction (0x04), the
@ prefetch abort (0x0c) and the data abort (0x10) here, on both cores. Each entry saves r0 to r12 into the frame of
@ the core it runs on, using only its banked sp, which it never gives back: crash_handle never returns. Then
@ crash_entry adds the faulting mode's sp and lr, the exception's lr and the faulting cpsr, and calls
@ crash_handle(frame, kind) on the core's own crash stack with IRQ and FIQ off.

    .syntax unified
    .arm
    .section .text.crash, "ax"

@ Frame words, as crash.c reads them.
    .equ FRAME_SP, 13 * 4
    .equ FRAME_LR, 14 * 4
    .equ FRAME_RETURN, 15 * 4
    .equ FRAME_CPSR, 16 * 4
@ Each core's crash stack, as crash.c sizes it.
    .equ STACK_BYTES, 1024

.macro ENTRY name, kind
    .global \name
\name:
    ldr     sp, =0x60000000
    ldrb    sp, [sp]
    cmp     sp, #0x55
    ldreq   sp, =crash_frame_cpu
    ldrne   sp, =crash_frame_cop
    stmia   sp, {r0-r12}
    mov     r0, sp
    mov     r1, #\kind
    b       crash_entry
.endm

ENTRY crash_undef, 1
ENTRY crash_prefetch, 3
ENTRY crash_data, 4

crash_entry:
    str     lr, [r0, #FRAME_RETURN]
    mrs     r2, spsr
    str     r2, [r0, #FRAME_CPSR]
    mrs     r3, cpsr
    orr     r3, r3, #0xc0
    msr     cpsr_c, r3
    @ The faulting mode's banked sp and lr: user mode's are system mode's.
    and     r4, r2, #0x1f
    cmp     r4, #0x10
    moveq   r4, #0x1f
    orr     r4, r4, #0xc0
    msr     cpsr_c, r4
    str     sp, [r0, #FRAME_SP]
    str     lr, [r0, #FRAME_LR]
    msr     cpsr_c, r3
    ldr     r2, =crash_frame_cpu
    cmp     r0, r2
    ldreq   sp, =crash_stack_cpu + STACK_BYTES
    ldrne   sp, =crash_stack_cop + STACK_BYTES
    bl      crash_handle
1:  b       1b
    .ltorg
