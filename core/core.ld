/* Places the core in the RAM after Apple's image, which runs at its image offsets through the alias at 0. The
 * loaded part ends at __image_end and is appended to osos. It starts at 0x736000, past the end of the 5.5G's padded
 * osos, so one core is past the stock image on both the 5G (0x735a00) and the 5.5G (0x736000). .bss follows it in
 * RAM and is not in the image: the first hook to run zeroes it, because nothing else does. Apple's statics begin at
 * 0x10800004, which 1.3's scatter-load table at 0x84064 gives. */

INCLUDE apple.ld

ENTRY(hook_boot)

SECTIONS
{
    . = 0x736000;
    __image_start = .;
    .text : { *(.text.hooks) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    . = ALIGN(4);
    __image_end = .;
    .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(8); __bss_end = .; }
    /* What must survive a warm reset: nothing zeroes it, so the crash record (crash.c) checks itself. */
    .noinit (NOLOAD) : { *(.noinit) . = ALIGN(8); __noinit_end = .; }
    ASSERT(__noinit_end <= 0x800000, "the core runs into Apple's statics at 0x800000")
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
}
