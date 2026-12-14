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

@ The EQ pre-cut (ticket 0242, eq.c). Apple's EQ loader 0x23fe3c has copied the preset's records into the EQ block at
@ 0x40000fe4 and is about to mark it ready; r6 holds the block. lr was pushed on entry and the loop's calls spent it.
HOOK hook_eq_precut, core_eq_precut, mov r0, #1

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

@ --- Long audiobook fixes (ticket 0242; the 4G's are ticket 0071) ---
@ Routines that build.py's AUDIOBOOK_FIXES branch to from Apple's code. They stay in .text.hooks, which the link
@ keeps with hook_boot, because nothing in the link refers to them. They reach Apple's code through absolute
@ addresses, which the core's link does not relocate. The 3.1.1 findings are in rainbos-4g's
@ docs/research/audiobook-limits-measured.md; the 1.3 sites are in docs/research/video-core-address-map.md.
    .section .text.hooks, "ax"

@ The MP4 parser's mdhd case, at 0x22bbd8, has read the box's first 0x18 bytes into r4 and found a version other than
@ 0 in r0, which stock refuses. For version 1 this reads the last 12 bytes, stores the timescale, at r4 + 0x14 in
@ version 1, at track + 0x40 and the 64-bit duration, saturated to 32 bits, at track + 0x44, counts the box's 0x24
@ bytes in r6 and goes on where the version 0 path does. Registers as the parser holds them: r7 the track, sl the
@ file and sp its frame, so the extra bytes go below sp.
    .global ab_mdhd_version
ab_mdhd_version:
    cmp     r0, #1
    ldrne   pc, =0x22bc5c           @ any other version: stock's refusal, -4
    sub     sp, sp, #12
    mov     r0, sl
    mov     r1, sp
    mov     r2, #12
    adr     lr, 1f
    ldr     pc, =0x228a68           @ the parser's read: (file, buffer, bytes) -> bytes read
1:  cmp     r0, #12
    addne   sp, sp, #12
    mvnne   r0, #0
    ldrne   pc, =0x22bc60           @ a short read fails the parse
    add     r0, r4, #0x14
    bl      ab_be32
    str     r0, [r7, #0x40]
    mov     r0, sp
    bl      ab_be32
    mov     r3, r0                  @ the duration's high word
    add     r0, sp, #4
    bl      ab_be32
    cmp     r3, #0
    mvnne   r0, #0
    str     r0, [r7, #0x44]
    add     sp, sp, #12
    add     r6, r6, #0x24
    ldr     pc, =0x22bcc0           @ the parser's loop, after the version 0 path
    .ltorg

@ The track cache's read 0x2038b0, from 0x203a10, when no segment holds the whole request: r4 the bytes asked for,
@ r5 the segment that holds the position or 0, r6 the cache, sb the file's size, the file at sp + 8. A segment holds
@ the file from + 0xc, filled for + 0x10 bytes. Stock reads from the disk when the request ends before the end of
@ the file and otherwise copies from the cache, filled or not: with no segment at the position, the copy at 0x203b3c
@ reads through a null pointer; while the cache is still filling, it returns what the unfilled buffer holds. Now a
@ request that reaches the end copies from the cache only when the segment is filled to the end, and reads from the
@ disk otherwise. A read at or past the end still returns 5, end of file, as stock does.
    .global ab_cache_read
ab_cache_read:
    ldr     r0, [sp, #8]
    adr     lr, 1f
    ldr     pc, =0x11b5a8           @ the file's position
1:  add     r1, r0, r4
    cmp     r1, sb
    ldrcc   pc, =0x203a40           @ the request ends before the end: the disk, as stock
    cmp     r0, sb
    ldrcs   pc, =0x203b30           @ at or past the end: unlock, 5
    cmp     r5, #0
    ldreq   pc, =0x203a40           @ nothing cached here: the disk
    ldr     r1, [r5, #0xc]
    ldr     r2, [r5, #0x10]
    add     r1, r1, r2
    cmp     r1, sb
    ldrcc   pc, =0x203a40           @ the cache is not filled to the end yet: the disk
    ldr     pc, =0x203a24           @ stock's copy from the cache
    .ltorg

@ The AAC decoder's seek in fast RAM, from 0x40008c40 (build.py's fix at image 0x72e83c), with r0 the frame to play
@ from plus 1 and r1 the player. Stock passes (frame + 1) * 1024 as a 32-bit int to 0x4001dce0, which stores it
@ sign-extended in the player's 64-bit sample counter at + 0x2de8 under the player's lock at + 0x2df0, and then tells
@ the player through 0x4001dc0c. This does the same with the count in 64 bits, and returns 1 for the decoder
@ through its own push {r4, r5, r6, lr}. Changes r0 to r3, ip and lr, as a call there does.
    .global ab_aac_seek_samples
ab_aac_seek_samples:
    mov     r5, r1
    mov     r6, r0
    add     r0, r5, #0x2000
    add     r0, r0, #0xdf0
    adr     lr, 1f
    ldr     pc, =0x235df8           @ lock
1:  add     r0, r5, #0x3000
    mov     r1, r6, lsl #10
    str     r1, [r0, #-0x218]       @ the count's low word
    mov     r1, r6, lsr #22
    str     r1, [r0, #-0x214]       @ its high word
    add     r0, r5, #0x2000
    add     r0, r0, #0xdf0
    adr     lr, 2f
    ldr     pc, =0x235dc0           @ unlock
2:  mov     r0, r5
    adr     lr, 3f
    ldr     pc, =0x4001dc0c         @ tell the player, as 0x4001dce0 does
3:  mov     r0, #1
    ldmfd   sp!, {r4, r5, r6, pc}
    .ltorg

@ r0 points at a big-endian word; returns it. Changes r1 and r2 only.
ab_be32:
    ldrb    r1, [r0]
    ldrb    r2, [r0, #1]
    orr     r1, r2, r1, lsl #8
    ldrb    r2, [r0, #2]
    orr     r1, r2, r1, lsl #8
    ldrb    r2, [r0, #3]
    orr     r0, r2, r1, lsl #8
    mov     pc, lr

@ --- end of long audiobook fixes ---

@ --- Now Playing list fix (ticket 0242; the 4G's is ticket 0095) ---
@ Apple's 0x1120bc, which builds a list's order cache, from its second instruction on: build.py's NOW_PLAYING_FIXES
@ branch from its first, the push here, to now_playing.c's np_build_order, which calls this.
    .section .text.hooks, "ax"
    .global np_build_order_stock
np_build_order_stock:
    push    {r4, r5, r6, r7, r8, lr}
    ldr     pc, =0x1120c0
    .ltorg
@ --- end of Now Playing list fix ---
