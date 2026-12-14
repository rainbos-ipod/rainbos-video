@ The hook stubs, for RetailOS 1.3 on the Video. Each Apple site holds `bl <stub>` in place of one instruction. A stub
@ saves what C may change, calls the core, restores, runs the instruction the bl replaced, and returns after the site.
@ Each site is chosen so that lr is free there and the replaced instruction does not depend on where it runs.
@
@ The words after each `_displaced` label must equal the stock instruction at the site; build.py checks them. The
@ sites and the registers they hold are in docs/research/video-core-address-map.md.

    .syntax unified
    .arm
    .section .text.hooks, "ax"

.macro HOOK name, func, displaced:vararg
    .global \name
\name:
    stmfd   sp!, {r0-r4, r12, lr}
    mrs     r4, cpsr
    stmfd   sp!, {r4}
    bl      \func
    ldmfd   sp!, {r4}
    msr     cpsr_f, r4
    ldmfd   sp!, {r0-r4, r12, lr}
    .global \name\()_displaced
\name\()_displaced:
    \displaced
    mov     pc, lr
.endm

@ The database load 0xb4a64, after its push: the data volume is mounted. r0 still holds the load's argument, the
@ music manager, which core_boot takes.
HOOK hook_boot, core_boot, mov r4, r0

@ The iTunesDB importer 0xaf930's normal exit, after the library is in memory, before it closes the file with 0x8f184.
@ 3.1.1's exit adds 0x64; 1.3's adds 0x60.
HOOK hook_import, core_import, add r0, sp, #0x60

@ The event loop 0x151714, after its receive 0x151bc4 has spent lr: several times a second in the interface task.
@ 1.3 loads the handler table into r5 from the loop's object in r4, where 3.1.1 loads it into r4 from r5.
HOOK hook_event, core_event, ldr r5, [r4, #0x20]

@ The About screen's version, 0x9ee70, after 0x188edc and 0x188d94 have formatted Apple's version as a C string at
@ sp + 0x24, in a buffer of 100 bytes, and before 0x92948 copies it to a counted string at sp + 0x88.
@ core_about_version(text) rewrites it. The call to 0x188d94 spent lr, so it is free here.
    .global hook_about_version
hook_about_version:
    stmfd   sp!, {r0-r4, r12, lr}
    mrs     r4, cpsr
    stmfd   sp!, {r4}
    add     r0, sp, #(8 * 4 + 0x24)
    bl      core_about_version
    ldmfd   sp!, {r4}
    msr     cpsr_f, r4
    ldmfd   sp!, {r0-r4, r12, lr}
    .global hook_about_version_displaced
hook_about_version_displaced:
    mov     r2, #0xff
    mov     pc, lr

@ The decoder step 0x24ab48 after its format step 0x249bc4, at 0x24ac78, `mov r6, r0`: sl the slot, r0 its length
@ in bytes. core_audio(slot, bytes) runs the extensions' stages on it in place. The call to 0x249bc4 spent lr.
    .global hook_audio
hook_audio:
    stmfd   sp!, {r0-r4, r12, lr}
    mrs     r4, cpsr
    stmfd   sp!, {r4}
    mov     r1, r0
    mov     r0, sl
    bl      core_audio
    ldmfd   sp!, {r4}
    msr     cpsr_f, r4
    ldmfd   sp!, {r0-r4, r12, lr}
    .global hook_audio_displaced
hook_audio_displaced:
    mov     r6, r0
    mov     pc, lr

@ The resource chain lookup 0x21f254 at its exit, 0x21f2a4, `ldr r0, [sp]`: r5 the type, r6 the ID, and the result
@ at sp, 0 if nothing in the chain answered (3.1.1 keeps it at sp + 4). core_resource(type, id, &result) may replace
@ it. The call through the provider's vtable spent lr, and the exit pops pc, so lr is free here.
    .global hook_resource
hook_resource:
    stmfd   sp!, {r0-r4, r12, lr}
    mrs     r4, cpsr
    stmfd   sp!, {r4}
    mov     r0, r5
    mov     r1, r6
    add     r2, sp, #(8 * 4)
    bl      core_resource
    ldmfd   sp!, {r4}
    msr     cpsr_f, r4
    ldmfd   sp!, {r0-r4, r12, lr}
    .global hook_resource_displaced
hook_resource_displaced:
    ldr     r0, [sp]
    mov     pc, lr

@ The script engine's global lookup, 0xd6220, once it has searched every range Apple keeps and found nothing: at
@ 0xd63c4, `cmp r0, #6`, which only that path reaches. A `b` replaces the compare, so this runs the rest of the lookup.
@ Registers as the lookup leaves them: r0 the untagged ID, r8 the caller's slot, r4 the found flag's word, which
@ holds 1, and r5 0. ID 6 is nil, found, as stock answers it. For any other ID the core is asked for a function
@ object; it is stored in the slot and the flag kept at 1, or nil is stored and the flag cleared, as the stock exit
@ at 0xd63d0 does. The lookup pushed {r4-r8, lr} on entry.
    .global hook_lookup
hook_lookup:
    cmp     r0, #6
    moveq   r1, #0x80000001
    ldreq   pc, =0xd6334            @ stock: store nil, found
    bl      core_function_object
    movs    r1, r0
    movne   r5, #1
    ldreq   r1, =0x80000001
    mov     r0, r8
    bl      apple_store_ref
    str     r5, [r4]
    mov     r0, #1
    ldmfd   sp!, {r4-r8, pc}
    .ltorg

@ void core_sync_code(void)
@ Commits the CPU's cache to memory and then discards it, so that the next fetch of code the core wrote through
@ the window at 0x10000000 reads what it wrote. The discard is Rockbox's commit_discard_idcache for the PP502x, whose
@ cache controller the PP5022 shares (R): it points every line's status word at an address nothing uses, marked
@ valid and clean. Interrupts stay off from the commit to the end of the discard, and nothing here writes to memory,
@ so no dirty line is lost.
    .global core_sync_code
core_sync_code:
    mrs     r12, cpsr
    orr     r3, r12, #0xc0
    msr     cpsr_c, r3
    ldr     r0, =0x6000c000
    ldr     r1, [r0]
    tst     r1, #1
    beq     2f
    ldr     r1, =0xf000f044
    ldr     r2, [r1]
    orr     r2, r2, #2
    str     r2, [r1]
1:  ldr     r2, [r0]
    tst     r2, #0x8000
    bne     1b
    ldr     r0, =0xf0004000
    add     r1, r0, #0x2000
    ldr     r2, =0x009fffff
1:  str     r2, [r0], #16
    cmp     r0, r1
    bne     1b
2:  msr     cpsr_c, r12
    mov     pc, lr
    .ltorg

@ The trampoline the loader copies for each extension hook. The site holds `b` to the copy. It saves the
@ registers and the flags, calls the handler with a pointer to r0-r12 and lr, restores them, runs the
@ instruction the site held and returns after the site. The loader fills the three words marked.
    .section .rodata.trampoline, "a"
    .global ext_trampoline, ext_trampoline_end
    .global ext_trampoline_displaced, ext_trampoline_return, ext_trampoline_handler
ext_trampoline:
    stmfd   sp!, {r0-r12, lr}
    mrs     r4, cpsr
    stmfd   sp!, {r4}
    add     r0, sp, #4
    mov     lr, pc
    ldr     pc, ext_trampoline_handler
    ldmfd   sp!, {r4}
    msr     cpsr_f, r4
    ldmfd   sp!, {r0-r12, lr}
ext_trampoline_displaced:
    .word   0                       @ the site's instruction
    ldr     pc, ext_trampoline_return
ext_trampoline_return:
    .word   0                       @ the site's address plus 4
ext_trampoline_handler:
    .word   0                       @ the handler
ext_trampoline_end:
