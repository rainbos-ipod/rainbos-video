/* The output's audio stages (API 1.6), the 4G core's (ticket 0107) on RetailOS 1.3 (ticket 0243). The core holds
 * 0x24ac78 in the decoder step 0x24ab48, the counterpart of 3.1.1's DSP chain 0x115b68: after the decoder, Apple's EQ
 * 0x2403c4, the level meter and the format step 0x249bc4, the slot is final 16-bit interleaved stereo at the output
 * rate. Extensions add stages with the API's add_audio; the core runs them on each slot in the order
 * of their numbers. A stage that returns nonzero ends the chain for that slot: each stage after it is called with no
 * frames instead, so that it knows the slot passed it by. With no stage the slot passes as Apple left it. */

#include "rainbos.h"

typedef unsigned int u32;

#define MAX_STAGES 8

/* Initialised data is reloaded at every start, so the count is 0 until a stage is added, however early a slot
 * comes; .bss is zeroed only at the first hook. Each stage is in place before the count that publishes it. */
__attribute__((section(".data"))) static volatile u32 n_stages = 0;
static struct {
    unsigned order;
    rainbos_audio stage;
} stages[MAX_STAGES];

/* The API's add_audio: from rainbos_init, before any music plays. Interrupts stay off while the table moves, so
 * the output worker never sees it half moved. */
int core_add_audio(unsigned order, rainbos_audio stage)
{
    u32 cpsr, off;
    if (!stage)
        return -1;
    __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0xc0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(off)::"memory");
    u32 n = n_stages;
    int ok = n < MAX_STAGES;
    if (ok) {
        u32 at = n;
        while (at > 0 && stages[at - 1].order > order) {
            stages[at] = stages[at - 1];
            at--;
        }
        stages[at].order = order;
        stages[at].stage = stage;
        n_stages = n + 1;
    }
    __asm__ volatile("msr cpsr_c, %0" ::"r"(cpsr) : "memory");
    return ok ? 0 : -1;
}

/* From hook_audio: the slot and its length in bytes. */
void core_audio(u32 *slot, u32 bytes)
{
    u32 frames = bytes / 4, n = n_stages;
    if (!frames)
        return;
    for (u32 i = 0; i < n; i++)
        if (stages[i].stage(slot, frames))
            frames = 0;
}
