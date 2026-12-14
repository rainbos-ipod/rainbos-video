/* An extension that crashes the player on purpose, for the Video's crash screen (ticket 0241), as rainbos-4g's
 * research/0098-crash-test does on the 4G mono. Never released.
 *
 * RainbOS\crash-test.txt says how, in its first word:
 *
 *   undef  an undefined instruction in this extension, on the CPU, at the first event 8 s after reset
 *   data   a data abort in this extension, the same way: rainbow-emu has no aborts, so the extension enters the
 *          data-abort vector as the ARM7TDMI does, in abort mode with lr the faulting instruction + 8
 *   init   an undefined instruction in rainbos_init, as the extension loads
 *   core   an undefined instruction in Apple's code, outside this extension: it rewrites 1.3's event loop at
 *          0x151744 as it loads, so the first event with a handler table after that faults there
 *
 * With no file, or another word, it does nothing. */

/* 1.3's own file calls, not the 3.1.1-shaped ones rainbos.h gives extensions by default. */
#define RAINBOS_APPLE_FILES
#include "rainbos.h"

typedef unsigned int u32;

extern void *apple_open(int volume, const char *path, int mode, unsigned block_bytes);
extern int apple_read(void *file, void *buf, unsigned len);
extern int apple_close(void *file);

#define USEC_TIMER (*(volatile u32 *)0x60005010)
#define CRASH_AT_US 8000000u
/* The event loop's `add r3, sp, #4`, after its test of the handler table. */
#define APPLE_SITE 0x151744
#define APPLE_WORD 0xe28d3004u
#define UNDEFINED 0xe7f000f0u

enum { NONE, UNDEF, DATA, INIT, CORE };
static u32 mode;

static void undefined(void)
{
    __asm__ volatile(".word 0xe7f000f0");
}

/* What the ARM7TDMI does on a data abort at label 1: abort mode with IRQ and FIQ off, spsr the faulting cpsr, lr
 * the faulting instruction + 8, and a jump to the vector at 0x10. */
static void data_abort(void)
{
    __asm__ volatile("mrs   r0, cpsr\n"
                     "      mov   r1, #0xd7\n"
                     "      msr   cpsr_c, r1\n"
                     "      msr   spsr_cf, r0\n"
                     "      adr   lr, 1f + 8\n"
                     "      mov   pc, #0x10\n"
                     "1:    ldr   r0, [r0]\n" ::: "r0", "r1", "lr", "memory");
}

void on_event(rainbos_u32 *r)
{
    (void)r;
    if (USEC_TIMER < CRASH_AT_US)
        return;
    if (mode == UNDEF)
        undefined();
    else if (mode == DATA)
        data_abort();
}

static u32 read_mode(void)
{
    static const char *const words[] = {"", "undef", "data", "init", "core"};
    char buf[8] = {0};
    void *f = apple_open(0, "RainbOS\\crash-test.txt", 1, 0x400);
    if ((int)f <= 0)
        return NONE;
    apple_read(f, buf, sizeof buf - 1);
    apple_close(f);
    for (u32 m = UNDEF; m <= CORE; m++) {
        const char *w = words[m];
        u32 i = 0;
        while (w[i] && w[i] == buf[i])
            i++;
        if (!w[i] && (buf[i] == 0 || buf[i] == '\n' || buf[i] == ' ' || buf[i] == '\r'))
            return m;
    }
    return NONE;
}

void rainbos_init(const struct rainbos_api *api)
{
    static const char *const said[] = {"crash-test: idle", "crash-test: undef", "crash-test: data", "crash-test: init",
                                       "crash-test: core"};
    mode = read_mode();
    api->log(said[mode]);
    if (mode == INIT)
        undefined();
    if (mode == CORE)
        api->patch_word(APPLE_SITE, APPLE_WORD, UNDEFINED);
}
