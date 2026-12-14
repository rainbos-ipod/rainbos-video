/* The EQ pre-cut and the fast EQ, the RainbOS 4G core's (ticket 0069) on RetailOS 1.3 (ticket 0242).
 *
 * 1.3's EQ is 3.1.1's, instruction for instruction: it scales each 16-bit sample up by 2^9, runs it through up to
 * five Q24 biquads and clamps it back to 16 bits in its scaling pass with no pre-cut, so a preset that boosts
 * clips any loud content at its boost. R & B gives +7.4 dB at 100 Hz and clips everything there above -7.4 dBFS. The
 * fix lowers the preset's software stages by their peak gain as the loader fills the EQ block: the loader 0x23fe3c
 * copies the records of the preset's filter numbers into the block, and hook_eq_precut runs just before it marks
 * the block ready, at 0x23ff74. The core sweeps the cascade of the stages the block flags as software biquads over
 * the whole band, finds the peak power gain, and scales b0, b1 and b2 of the first flagged stage by 1/peak, a little
 * more, for each of the two rate sets. A preset that only cuts is left exactly as Apple made it, and with EQ off the
 * loader skips the block and this never runs. The codec's bass and treble records are not touched.
 *
 * Because the sweep reads the block, not Apple's table, it covers any record the loader copies, including records
 * an extension appends to the table (ticket 0073). */

typedef unsigned int u32;
typedef unsigned char u8;
typedef int s32;
typedef long long s64;
typedef unsigned long long u64;

/* The EQ block in fast RAM: a lock byte, a ready byte, one flag byte per stage (1 for a software biquad), then from
 * + 8 the coefficients of the five stages at 44.1 kHz and from + 0x6c at 48 kHz, each b0 b1 b2 -a1 -a2 in Q24.
 * 3.1.1's block keeps the lock, ready and flags in words. */
#define EQ_BLOCK 0x40000fe4
#define EQ_STAGES 5
#define EQ_FLAGS (EQ_BLOCK + 0x02)
#define EQ_44K (EQ_BLOCK + 0x08)
#define EQ_48K (EQ_BLOCK + 0x6c)

#define ONE_Q16 (1LL << 16)
#define ONE_Q24 (1 << 24)
#define ONE_Q30 (1 << 30)
/* A power gain beyond 2^15, 45 dB, is no filter anyone asks for; capping there in Q16 keeps the products of two
 * gains in 64 bits. */
#define POWER_CAP (1LL << 31)

/* The sweep: from 20 Hz at 44.1 kHz up to half the rate, in octaves of 24 even steps. Each octave starts where
 * the last ended and its step is twice the last's, so only the first angle and step are constants: cos and sin of
 * 2 pi 20 / 44100 and of a 24th of it, in Q30. */
#define SWEEP_COS 0x3fffeef9
#define SWEEP_SIN 0x2eafba
#define STEP_COS 0x3ffffff8
#define STEP_SIN 0x1f1fd
#define STEPS_PER_OCTAVE 24
#define OCTAVES 11

/* 1/64 more cut than the peak, about 0.14 dB, for a peak that falls between the sweep's steps. */
#define MARGIN_SHIFT 6

static u64 udiv64(u64 n, u64 d)
{
    u64 q = 0, r = 0;
    for (int i = 63; i >= 0; i--) {
        r = r << 1 | (n >> i & 1);
        if (r >= d) {
            r -= d;
            q |= 1ULL << i;
        }
    }
    return q;
}

static u64 isqrt64(u64 x)
{
    u64 r = 0, bit = 1ULL << 62;
    while (bit > x)
        bit >>= 2;
    while (bit) {
        if (x >= r + bit) {
            x -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

static s64 q30(s64 a, s32 b)
{
    return a * b >> 30;
}

/* |p0 + p1 e^-jw + p2 e^-2jw|^2 in Q48, from Q24 coefficients and cos and sin of w and 2w in Q30. */
static u64 power(s32 p0, s32 p1, s32 p2, s32 c1, s32 s1, s32 c2, s32 s2)
{
    s64 re = p0 + q30(p1, c1) + q30(p2, c2);
    s64 im = q30(p1, s1) + q30(p2, s2);
    return (u64)(re * re) + (u64)(im * im);
}

/* The power gain of the flagged stages at angle w, in Q16. */
static s64 cascade(const s32 *coef, const u8 *flags, s32 c1, s32 s1)
{
    s32 c2 = (s32)(((s64)c1 * c1 >> 29) - ONE_Q30), s2 = (s32)((s64)s1 * c1 >> 29);
    s64 gain = ONE_Q16;
    for (int i = 0; i < EQ_STAGES; i++, coef += 5) {
        if (flags[i] != 1)
            continue;
        u64 num = power(coef[0], coef[1], coef[2], c1, s1, c2, s2);
        u64 den = power(ONE_Q24, -coef[3], -coef[4], c1, s1, c2, s2);
        while (num >> 46) {
            num >>= 1;
            den >>= 1;
        }
        s64 r = den ? (s64)udiv64(num << 16, den) : POWER_CAP;
        gain = gain * (r < POWER_CAP ? r : POWER_CAP) >> 16;
        if (gain > POWER_CAP)
            gain = POWER_CAP;
    }
    return gain;
}

static s64 peak_gain(const s32 *coef, const u8 *flags)
{
    s64 peak = cascade(coef, flags, ONE_Q30, 0), g;
    s32 c = SWEEP_COS, s = SWEEP_SIN, dc = STEP_COS, ds = STEP_SIN;
    for (int o = 0; o < OCTAVES; o++) {
        for (int k = 0; k < STEPS_PER_OCTAVE && s >= 0; k++) {
            if ((g = cascade(coef, flags, c, s)) > peak)
                peak = g;
            s32 nc = (s32)(q30(c, dc) - q30(s, ds));
            s = (s32)(q30(s, dc) + q30(c, ds));
            c = nc;
        }
        s32 ndc = (s32)(((s64)dc * dc >> 29) - ONE_Q30);
        ds = (s32)((s64)ds * dc >> 29);
        dc = ndc;
    }
    if ((g = cascade(coef, flags, -ONE_Q30, 0)) > peak)
        peak = g;
    return peak;
}

static void precut(s32 *coef, const u8 *flags)
{
    int first = 0;
    while (first < EQ_STAGES && flags[first] != 1)
        first++;
    if (first == EQ_STAGES)
        return;
    s64 peak = peak_gain(coef, flags);
    if (peak <= ONE_Q16)
        return;
    /* The amplitude cut in Q24 is sqrt(2^48 / (peak / 2^16)) = 2 sqrt(2^62 / peak). */
    s64 cut = (s64)isqrt64(udiv64(1ULL << 62, (u64)peak)) * 2;
    cut -= cut >> MARGIN_SHIFT;
    s32 *b = coef + 5 * first;
    for (int i = 0; i < 3; i++)
        b[i] = (s32)((s64)b[i] * cut >> 24);
}

/* hook_eq_precut, inside Apple's EQ loader with the block filled and not yet ready. */
void core_eq_precut(void)
{
    const u8 *flags = (const u8 *)EQ_FLAGS;
    precut((s32 *)EQ_44K, flags);
    precut((s32 *)EQ_48K, flags);
}

/* The fast EQ (ticket 0069, amended 2026-12-06). Apple's veneer 0x845ac called its fast-RAM EQ 0x40000ed0 once
 * per 128 frames; the build points it here instead. Same checks, same lock, same filters and the same samples
 * out, but no scaling passes, which cost 28 instructions a frame with EQ on, and filter passes from eqfast.S at
 * about 20 instructions a frame a stage instead of 28. With no software stage, as in the presets Apple gives the
 * codec's bass and treble alone, the slot is left alone: Apple's scaling in and out gave back every sample.
 *
 * The passes run from fast RAM, where the build wrote them over Apple's EQ code (its 668 bytes); the first
 * half of Apple's 1 KiB work buffer holds one channel at a time. core_eq_fast_init checks at boot that fast RAM
 * holds them; if not, they run from SDRAM. */

#define EQ_LOCK (*(volatile u8 *)EQ_BLOCK)
#define EQ_READY (*(volatile u8 *)(EQ_BLOCK + 0x01))
#define EQ_HISTORY (EQ_BLOCK + 0xd0)
#define EQ_WORK ((s32 *)0x40001154)
#define EQ_MAX_SAMPLES 256
/* The sample rate in the queue Apple's EQ is given (3.1.1: + 0x8c). */
#define QUEUE_RATE 0x84
#define IRAM_A 0x40000214u
#define IRAM_B 0x40000ed0u

extern char eqfast_a[], eqfast_a_end[], eqfast_b[], eqfast_b_end[];
extern char eq_32_32_even[], eq_32_32_odd[], eq_32_16_even[], eq_32_16_odd[];
extern char eq_16_32_even[], eq_16_32_odd[], eq_16_16_even[], eq_16_16_odd[];
extern void eq_pass(const void *entry, s32 *coef, s32 *hist, void *in, void *out, u32 frames);

/* By (first stage, last stage): which pass, at its even and odd entries. */
static char *const passes[4][2] = {
    {eq_32_32_even, eq_32_32_odd},
    {eq_32_16_even, eq_32_16_odd},
    {eq_16_32_even, eq_16_32_odd},
    {eq_16_16_even, eq_16_16_odd},
};
/* What to add to a pass's SDRAM address for its fast-RAM copy, by block; 0 until the check passes. */
static u32 to_iram_a, to_iram_b;

static int same(u32 iram, const char *start, const char *end)
{
    const volatile u32 *a = (const volatile u32 *)iram;
    const u32 *b = (const u32 *)start;
    for (u32 i = 0; i < (u32)(end - start) / 4; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

/* At boot: 1 if fast RAM holds both blocks of passes, which the EQ then runs there; 0 if not. */
int core_eq_fast_init(void)
{
    if (!same(IRAM_A, eqfast_a, eqfast_a_end) || !same(IRAM_B, eqfast_b, eqfast_b_end))
        return 0;
    to_iram_a = IRAM_A - (u32)eqfast_a;
    to_iram_b = IRAM_B - (u32)eqfast_b;
    return 1;
}

static const void *entry(u32 kind, u32 odd)
{
    char *p = passes[kind][odd];
    return p + (p >= eqfast_b && p < eqfast_b_end ? to_iram_b : to_iram_a);
}

/* Apple's fast-RAM EQ's interface: (queue, flags, 16-bit interleaved stereo, samples, bits per sample). */
void core_eq_run(const unsigned char *queue, u32 flags, short *buf, s32 samples, u32 bits)
{
    if (!flags || samples > EQ_MAX_SAMPLES || !(flags & 2) || bits != 16)
        return;
    u32 rate = *(const u32 *)(queue + QUEUE_RATE);
    s32 *coef;
    if (rate == 44100)
        coef = (s32 *)EQ_44K;
    else if (rate == 48000)
        coef = (s32 *)EQ_48K;
    else
        return;
    if (!EQ_READY)
        return;
    EQ_LOCK = 1;
    const volatile u8 *flag = (const volatile u8 *)EQ_FLAGS;
    u32 stage[EQ_STAGES], n = 0;
    for (u32 i = 0; i < EQ_STAGES; i++)
        if (flag[i])
            stage[n++] = i;
    u32 frames = samples > 0 ? (u32)samples / 2 : 0;
    for (u32 ch = 0; n && frames && ch < 2; ch++) {
        for (u32 k = 0; k < n; k++) {
            u32 first = k == 0, last = k == n - 1, i = stage[k];
            eq_pass(entry(first << 1 | last, frames & 1), coef + 5 * i, (s32 *)(EQ_HISTORY + 32 * i + 16 * ch),
                    first ? (void *)(buf + ch) : EQ_WORK, last ? (void *)(buf + ch) : EQ_WORK, frames);
        }
    }
    EQ_LOCK = 0;
}
