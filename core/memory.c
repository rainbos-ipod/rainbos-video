/* API 1.4: counted memory (ticket 0244), as on the 4G's core. alloc takes a block from Apple's heap with a header
 * of two words, a tag over its owner and the bytes asked for, and counts the bytes against the extension whose code
 * called it; free gives the block back and takes the bytes off. The counts are the heap each owner holds and the
 * most it has held. */

#include "rainbos.h"

typedef unsigned int u32;

extern void *apple_alloc(u32 bytes, int how);
extern void apple_free(void *block);
extern int core_ext_at(u32 at);

#define MAX_OWNERS 24
#define OWNER_OTHER MAX_OWNERS
#define N_OWNERS (MAX_OWNERS + 1)
#define ALLOC_TAG 0x52424100u
#define ALLOC_HEADER 8

static u32 held[N_OWNERS], peak[N_OWNERS];

static u32 irq_off(void)
{
    u32 cpsr, off;
    __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0xc0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(off)::"memory");
    return cpsr;
}

static void irq_restore(u32 cpsr) { __asm__ volatile("msr cpsr_c, %0" ::"r"(cpsr) : "memory"); }

static void *counted_alloc(u32 owner, u32 bytes)
{
    if (bytes > 0x7fffff00u)
        return 0;
    u32 *block = apple_alloc(bytes + ALLOC_HEADER, 2);
    if (!block)
        return 0;
    block[0] = ALLOC_TAG | owner;
    block[1] = bytes;
    u32 cpsr = irq_off();
    held[owner] += bytes;
    if (held[owner] > peak[owner])
        peak[owner] = held[owner];
    irq_restore(cpsr);
    return block + 2;
}

/* A block without the tag did not come from alloc: it goes back to Apple's allocator as it is. */
void core_free(void *p)
{
    if (!p)
        return;
    u32 *block = (u32 *)p - 2, owner = block[0] - ALLOC_TAG;
    if ((block[0] & ~0xffu) != ALLOC_TAG || owner >= N_OWNERS) {
        apple_free(p);
        return;
    }
    u32 cpsr = irq_off();
    held[owner] -= block[1] <= held[owner] ? block[1] : held[owner];
    irq_restore(cpsr);
    block[0] = 0;
    apple_free(block);
}

/* The caller's return address says which extension asked. */
__attribute__((noinline)) void *core_alloc(u32 bytes)
{
    int ext = core_ext_at((u32)__builtin_return_address(0));
    return counted_alloc(ext >= 0 && ext < MAX_OWNERS ? (u32)ext : OWNER_OTHER, bytes);
}

/* The heap an extension holds now and the most it has held, for the heap report. */
u32 core_heap_held(u32 ext) { return ext < N_OWNERS ? held[ext] : 0; }
u32 core_heap_peak(u32 ext) { return ext < N_OWNERS ? peak[ext] : 0; }
