@ The EQ's filter passes, ticket 0069 (amended 2026-12-06). eq.c's core_eq_run, which
@ Apple's EQ veneer 0x845ac calls in place of its fast-RAM EQ, runs one pass a software stage a channel. A pass is
@ Apple's Direct Form I biquad, y = (b0 x + b1 x1 + b2 x2 + A1 y1 + A2 y2) >> 24 in 64 bits, kept to 32 bits,
@ sample for sample, but:
@
@ - the first stage reads the slot's 16-bit samples and scales them by 2^9 itself, and the last writes the slot
@   with Apple's clamp, so the separate scaling passes go;
@ - each pass is unrolled by two frames and swaps the history registers' roles between the halves, so the history
@   never moves between registers;
@ - each multiply takes a sample or the history as its Rs, the operand the ARM7TDMI's multiplier ends early on,
@   which is shorter than Apple's coefficients.
@
@ Both blocks are position independent: build.py writes them over Apple's EQ code in the image's fast-RAM block,
@ at 0x40000214 (eqfast_a) and 0x40000ed0 (eqfast_b), and the core keeps this copy in SDRAM for when that fast RAM
@ does not hold them.
@
@ Registers in a pass: r0 the input, r1 the output, r2-r6 b0 b1 b2 A1 A2, r7-r10 x1 x2 y1 y2 on entry to the even
@ half, r11 and r12 the product, lr the input's end. Both pointers step 4 bytes a frame: one channel of the slot's
@ interleaved 16-bit frames, or the 32-bit work buffer. Each pass returns with `ldr pc, [sp], #4`.

    .syntax unified
    .arm

@ One frame. x1 in \xa, x2 in \xb, y1 in \ya, y2 in \yb; leaves x1 in \xb and y1 in \yb.
.macro HALF in16, out16, xa, xb, ya, yb
    smull   r11, r12, r4, \xb
    .if \in16
    ldrsh   \xb, [r0], #4
    mov     \xb, \xb, lsl #9
    .else
    ldr     \xb, [r0], #4
    .endif
    smlal   r11, r12, r3, \xa
    smlal   r11, r12, r2, \xb
    smlal   r11, r12, r6, \yb
    smlal   r11, r12, r5, \ya
    mov     \yb, r11, lsr #24
    orr     \yb, \yb, r12, lsl #8
    .if \out16
    @ Apple's out-converter: y >> 9, clamped to -32,768 .. 32,767. y >> 24 is 0 or -1 exactly when it fits.
    mov     r11, \yb, asr #9
    mov     r12, \yb, asr #24
    teq     r12, \yb, asr #31
    mvnne   r11, \yb, asr #31
    eorne   r11, r11, #0x8000
    strh    r11, [r1], #4
    .else
    str     \yb, [r1], #4
    .endif
.endm

@ A pass: enter at _even with the history as stored, or at _odd, for an odd frame count, with x1/x2 and y1/y2
@ swapped. Either way it ends after the odd half with the history back in r7-r10 as stored.
.macro PASS name, in16, out16
    .global \name\()_even, \name\()_odd
\name\()_even:
1:  HALF    \in16, \out16, r7, r8, r9, r10
\name\()_odd:
    HALF    \in16, \out16, r8, r7, r10, r9
    cmp     r0, lr
    bne     1b
    ldr     pc, [sp], #4
.endm

    .section .text.eqfast_a, "ax"
    .global eqfast_a, eqfast_a_end
eqfast_a:
    PASS    eq_16_16, 1, 1
    PASS    eq_32_16, 0, 1
    PASS    eq_32_32, 0, 0
eqfast_a_end:

    .section .text.eqfast_b, "ax"
    .global eqfast_b, eqfast_b_end
eqfast_b:
    PASS    eq_16_32, 1, 0
eqfast_b_end:

@ void eq_pass(const void *entry, s32 *coef, s32 *hist, void *in, void *out, u32 frames)
@ Runs one pass of `frames` frames, at least one, entering it at `entry`, its _even label for an even count and
@ its _odd label for an odd one, and stores the history back.
    .section .text.eq_pass, "ax"
    .global eq_pass
eq_pass:
    stmfd   sp!, {r4-r11, lr}
    ldr     r11, [sp, #36]
    ldr     r12, [sp, #40]
    stmfd   sp!, {r2}
    adr     lr, 2f
    stmfd   sp!, {r0, lr}
    mov     r0, r3
    mov     lr, r1
    ldmia   r2, {r7-r10}
    ldmia   lr, {r2-r6}
    mov     r1, r11
    add     lr, r0, r12, lsl #2
    tst     r12, #1
    movne   r11, r7
    movne   r7, r8
    movne   r8, r11
    movne   r11, r9
    movne   r9, r10
    movne   r10, r11
    ldr     pc, [sp], #4
2:  ldmfd   sp!, {r11}
    stmia   r11, {r7-r10}
    ldmfd   sp!, {r4-r11, pc}
