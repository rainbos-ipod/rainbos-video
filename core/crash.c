/* The crash screen, the crash report and leaving out the extension that crashed: the RainbOS 4G core's (ticket 0098),
 * on the Video (ticket 0241).
 *
 * crash.S takes Apple's undefined-instruction, prefetch-abort and data-abort vectors on both cores and calls
 * crash_handle with the faulting registers. It stops the other core and the music, works out whose code it was,
 * keeps a checksummed record in SDRAM past the core's .bss, draws a screen of its own through the BCM2722, and
 * restarts the player when a button is pressed. Nothing of Apple's runs from the fault on.
 *
 * At the next start crash_boot, before the loader, writes the record to RainbOS\crash.txt, and if an extension
 * crashed adds a mark for it, its file's name, size and sum, to RainbOS\skip.txt. The loader leaves out an
 * extension whose file matches a mark: replacing the file loads it again. */

#include "rainbos.h"
#include "files.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

#define REG32(a) (*(volatile u32 *)(a))
/* The core's data through SDRAM's uncached window at 0x10000000, which both cores see the same whatever the CPU's
 * cache holds. Code and data are linked at the cached alias at 0. */
#define UNCACHED(p) ((__typeof__(p))((u32)(p) | 0x10000000u))

extern u8 __image_start[], __image_end[];

#ifndef RAINBOS_VERSION
#define RAINBOS_VERSION "dev"
#endif

static const char CRASH_STEM[] = "RainbOS\\crash";
static const char SKIP_PATH[] = "RainbOS\\skip.txt";
#define KEPT_CRASHES 4

#define PROC_ID 0x60000000
#define CORE_CPU 0x55
#define CPU_CTL 0x60007000
#define COP_CTL 0x60007004
#define PROC_SLEEP 0x80000000u
/* The interrupt controller's enable-clear registers, each core's, both banks. */
#define CPU_INT_DIS 0x60004028
#define COP_INT_DIS 0x60004038
#define HI_BANK 0x100
#define DEV_RS 0x60006004
#define DEV_SYSTEM_RESET 4
#define USEC_TIMER 0x60005010
#define IIS_CONFIG 0x70002800
#define IIS_TX_ON 0x20000000
/* GPIO L3 is low on FireWire or charger power and L4 high on USB power (R: iPod5.5Firm, Rockbox). */
#define GPIOL_INPUT 0x6000d13c
/* The BCM2722's host port: data at + 0, the write address at + 0x10000, written as two halfwords, low first, and
 * control at + 0x30000, whose bit 1 reads set when the port takes a write (V: 1.3's routines at 0x287a6c and
 * 0x287be8). Its command interface, which the boot loader and Rockbox draw through (R: Rockbox's lcd-video.c): a
 * 320 by 240 RGB565 frame at chip address 0xe0000, command 0 at 0x1f8 with its complement in the high half, and 0x31
 * to control to run it. After 1.3 has started its own program on the chip, whether the chip still runs that command
 * needs a player; rainbow-emu runs it. */
#define BCM_DATA 0x30000000
#define BCM_WR_ADDR 0x30010000
#define BCM_CONTROL 0x30030000
#define BCM_WRITE_READY 0x02
#define BCM_FRAME 0xe0000
#define BCM_COMMAND 0x1f8
#define BCM_UPDATE 0xffff0000u
#define BCM_RUN 0x31
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
/* Each glyph's pixel is SCALE by SCALE on the panel, so the 4G's 26 columns and 15 lines fill the Video's screen. */
#define SCALE 2
#define WHITE 0xffff
#define BLACK 0x0000
/* The click wheel: a status is ready when bit 26 of +4 is set, and +0x40 then holds it; a button report ends in
 * 0x1a with bit 31 set, the buttons in bits 8 to 12. */
#define WHEEL 0x7000c100
#define WHEEL_READY 0x04000000

/* Where the record survives a warm reset, if anything does: in SDRAM past the core's .bss, below Apple's statics.
 * The 4G's core keeps a second copy in fast RAM that no code of Apple's writes; which fast RAM 1.3 leaves alone is
 * not known yet, so the Video's core keeps only this one. */
#define RECORD_BYTES 0x150
#define RECORD_MAGIC 0x52434252u /* "RBCR" */
#define STACK_WORDS 32
#define SCAN_WORDS 128
#define FILE_CHARS 32

enum { KIND_UNDEFINED = 1, KIND_PREFETCH = 3, KIND_DATA = 4 };
enum { FOUND_NONE, FOUND_PC, FOUND_LR, FOUND_STACK };

struct record {
    u32 magic, bytes, sum;
    u32 kind, core, us;
    u32 r[16];
    u32 cpsr;
    u32 found, found_at, offset;
    u32 file_bytes, file_sum;
    char file[FILE_CHARS];
    u32 core_sum;
    u32 stack_at, stack_words;
    u32 stack[STACK_WORDS];
};
_Static_assert(sizeof(struct record) <= RECORD_BYTES, "the record keeps the 4G's size");

__attribute__((section(".noinit"))) static struct record sdram_record;

/* crash.S's frames: r0 to r12, the faulting mode's sp and lr, the exception's lr and the faulting cpsr. */
#define FRAME_WORDS 17
u32 crash_frame_cpu[FRAME_WORDS], crash_frame_cop[FRAME_WORDS];
u32 crash_stack_cpu[256], crash_stack_cop[256];

/* Initialised data is reloaded at every start, .bss is not, so the count and the flag start at 0 however early a
 * fault comes. */
#define MAX_LOADED 24
__attribute__((section(".data"))) static volatile u32 n_loaded = 0;
__attribute__((section(".data"))) static volatile u32 handling = 0;
static volatile struct {
    u32 base, bytes, file_bytes, file_sum;
    const char *file;
} loaded[MAX_LOADED];

#define MAX_MARKS 8
static struct {
    u32 bytes, sum;
    char file[FILE_CHARS];
} marks[MAX_MARKS];
static u32 n_marks;
#define TEXT_BYTES 2048
static char text[TEXT_BYTES];

u32 crash_sum(const void *data, u32 bytes, u32 sum)
{
    const u8 *p = data;
    while (bytes--)
        sum = (sum ^ *p++) * 16777619u;
    return sum;
}

#define SUM_START 2166136261u

/* The loader tells the crash handler where each extension's block is, before it calls the extension's init. */
void crash_loaded(u32 base, u32 bytes, const char *file, u32 file_bytes, u32 file_sum)
{
    u32 n = *UNCACHED(&n_loaded);
    if (n == MAX_LOADED)
        return;
    __typeof__(&loaded[0]) l = UNCACHED(&loaded[n]);
    l->base = base;
    l->bytes = bytes;
    l->file = file;
    l->file_bytes = file_bytes;
    l->file_sum = file_sum;
    *UNCACHED(&n_loaded) = n + 1;
}

static int loaded_at(u32 address)
{
    for (u32 i = 0; i < *UNCACHED(&n_loaded); i++)
        if (address - UNCACHED(&loaded[i])->base < UNCACHED(&loaded[i])->bytes)
            return (int)i;
    return -1;
}

/* How many words from p can be read without leaving the RAM it is in: SDRAM, through the window or the alias at 0,
 * or the PP5022's 128 KiB of fast RAM. Every Video has at least 32 MiB of SDRAM. */
static u32 readable_words(u32 p, u32 limit)
{
    u32 end;
    if (p & 3)
        return 0;
    if (p < 0x02000000u)
        end = 0x02000000u;
    else if (p - 0x10000000u < 0x02000000u)
        end = 0x12000000u;
    else if (p - 0x40000000u < 0x20000u)
        end = 0x40020000u;
    else
        return 0;
    u32 n = (end - p) / 4;
    return n < limit ? n : limit;
}

static void bcm_wait(void)
{
    for (u32 i = 0; i < 100000 && !(*(volatile u16 *)BCM_CONTROL & BCM_WRITE_READY); i++)
        ;
}

static void bcm_address(u32 address)
{
    bcm_wait();
    *(volatile u16 *)BCM_WR_ADDR = (u16)address;
    *(volatile u16 *)BCM_WR_ADDR = (u16)(address >> 16);
}

#include "crashfont.inc"

#define SCREEN_LINES 15
#define LINE_CHARS 26
static char screen[SCREEN_LINES][LINE_CHARS + 1];
static u32 screen_line;

static void say(const char *t)
{
    if (screen_line == SCREEN_LINES)
        return;
    char *out = screen[screen_line++];
    u32 n = 0;
    while (*t && n < LINE_CHARS)
        out[n++] = *t++;
    out[n] = 0;
}

static const u8 *glyph(char c)
{
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    for (u32 i = 0; GLYPH_CHARS[i]; i++)
        if (GLYPH_CHARS[i] == c)
            return GLYPHS[i];
    return GLYPHS[sizeof GLYPH_CHARS - 2];
}

/* Draws the lines black on white into the chip's frame, a line every 8 glyph pixels from the top and a character
 * every 6 from 2 in, each glyph pixel SCALE by SCALE, and has the chip show the frame. */
static void draw_screen(void)
{
    static u16 row_pixels[SCREEN_WIDTH];
    for (u32 y = 0; y < SCREEN_HEIGHT; y++) {
        u32 gy = y / SCALE, row = gy / 8, dy = gy % 8;
        for (u32 x = 0; x < SCREEN_WIDTH; x++)
            row_pixels[x] = WHITE;
        if (row < SCREEN_LINES && dy < 7)
            for (u32 c = 0; screen[row][c]; c++) {
                u32 pixels = glyph(screen[row][c])[dy];
                for (u32 b = 0; b < 5; b++)
                    if (pixels & (0x10 >> b))
                        for (u32 s = 0; s < SCALE; s++)
                            row_pixels[(2 + c * 6 + b) * SCALE + s] = BLACK;
            }
        bcm_address(BCM_FRAME + y * SCREEN_WIDTH * 2);
        for (u32 x = 0; x < SCREEN_WIDTH; x += 2)
            REG32(BCM_DATA) = row_pixels[x] | (u32)row_pixels[x + 1] << 16;
    }
    bcm_address(BCM_COMMAND);
    REG32(BCM_DATA) = BCM_UPDATE;
    bcm_wait();
    *(volatile u16 *)BCM_CONTROL = BCM_RUN;
}

/* The wheel's buttons, or the last ones seen while it has nothing new. */
static u32 buttons(u32 last)
{
    if (!(REG32(WHEEL + 4) & WHEEL_READY))
        return last;
    u32 status = REG32(WHEEL + 0x40);
    REG32(WHEEL + 4) |= 0x0c000000;
    REG32(WHEEL) = 0x400a1f00;
    if ((status & 0x800000ffu) != 0x8000001au)
        return last;
    return (status >> 8) & 0x1f;
}

static char *hex_to(char *p, u32 v)
{
    *p++ = '0';
    *p++ = 'x';
    for (int s = 28; s >= 0; s -= 4)
        *p++ = "0123456789abcdef"[(v >> s) & 15];
    *p = 0;
    return p;
}

static char *text_to(char *p, const char *t)
{
    while (*t)
        *p++ = *t++;
    *p = 0;
    return p;
}

static const char *kind_name(u32 kind)
{
    return kind == KIND_UNDEFINED ? "undefined instruction" : kind == KIND_PREFETCH ? "prefetch abort" : "data abort";
}

/* Stops everything else: every interrupt, the other core and the music. */
static void stop_all(u32 me)
{
    REG32(CPU_INT_DIS) = ~0u;
    REG32(COP_INT_DIS) = ~0u;
    REG32(CPU_INT_DIS + HI_BANK) = ~0u;
    REG32(COP_INT_DIS + HI_BANK) = ~0u;
    REG32(me == CORE_CPU ? COP_CTL : CPU_CTL) = PROC_SLEEP;
    REG32(IIS_CONFIG) &= ~IIS_TX_ON;
}

/* Draws the crash screen from the record, waits for every button to be let go and one to be pressed, and restarts
 * the player. The backlight stays as 1.3 left it: where the Video's is driven from needs a player. */
static void show(const struct record *r)
{
    screen_line = 0;
    say("RainbOS stopped");
    say("");
    if (r->found != FOUND_NONE) {
        say(r->file);
        say("crashed the player:");
    } else {
        say("The firmware crashed:");
    }
    say(kind_name(r->kind));
    hex_to(text_to(text, "at "), r->r[15]);
    say(text);
    say(r->core == CORE_CPU ? "on the CPU." : "on the COP.");
    say("");
    if (r->found != FOUND_NONE) {
        say("It stays off until its");
        say("file changes. The report");
        say("is RainbOS\\crash.txt.");
    } else {
        say("If it happens again, hold");
        say("Menu and Play as the Apple");
        say("logo shows, to start with");
        say("no extensions.");
    }
    say("");
    say("Press any button to");
    say("restart.");
    draw_screen();

    u32 held = 0x1f;
    while (held)
        held = buttons(held);
    while (!held)
        held = buttons(held);
    REG32(DEV_RS) = DEV_SYSTEM_RESET;
    for (;;)
        ;
}

/* Set by the COP once its record is kept, for the CPU to show; set by the CPU as it takes over. */
__attribute__((section(".data"))) static volatile u32 cop_crashed = 0;
__attribute__((section(".data"))) static volatile u32 cpu_took_over = 0;
/* How long the COP waits for the CPU's interface task to show its crash before it shows it itself. */
#define COP_WAIT_US 2000000

/* Called by crash.S with IRQ and FIQ off, on this core's crash stack. Never returns. */
void crash_handle(u32 *frame, u32 kind)
{
    u32 me = REG32(PROC_ID) & 0xff;
    u32 bit = me == CORE_CPU ? 1 : 2, was;
    __asm__ volatile("swp %0, %1, [%2]" : "=&r"(was) : "r"(bit | 4), "r"(UNCACHED(&handling)) : "memory");
    if (was) {
        /* A fault while handling one, or both cores at once: the first record stands. */
        if (was & bit)
            REG32(DEV_RS) = DEV_SYSTEM_RESET;
        REG32(me == CORE_CPU ? CPU_CTL : COP_CTL) = PROC_SLEEP;
        for (;;)
            ;
    }
    if (me == CORE_CPU) {
        stop_all(me);
    } else {
        REG32(COP_INT_DIS) = ~0u;
        REG32(COP_INT_DIS + HI_BANK) = ~0u;
    }

    struct record *r = UNCACHED(&sdram_record);
    for (u32 i = 0; i < sizeof *r / 4; i++)
        ((u32 *)r)[i] = 0;
    r->magic = RECORD_MAGIC;
    r->bytes = sizeof *r;
    r->kind = kind;
    r->core = me;
    r->us = REG32(USEC_TIMER);
    for (u32 i = 0; i < 15; i++)
        r->r[i] = frame[i];
    r->r[15] = frame[15] - (kind == KIND_DATA ? 8 : 4);
    r->cpsr = frame[16];
    r->core_sum = crash_sum(__image_start, (u32)(__image_end - __image_start), SUM_START);
    u32 sp = r->r[13], n = readable_words(sp, SCAN_WORDS);
    r->stack_at = sp;
    r->stack_words = n < STACK_WORDS ? n : STACK_WORDS;
    for (u32 i = 0; i < r->stack_words; i++)
        r->stack[i] = ((volatile u32 *)sp)[i];

    int ext = loaded_at(r->r[15]);
    r->found = FOUND_PC;
    if (ext < 0) {
        ext = loaded_at(r->r[14]);
        r->found = FOUND_LR;
    }
    for (u32 i = 0; ext < 0 && i < n; i++) {
        ext = loaded_at(((volatile u32 *)sp)[i]);
        r->found = FOUND_STACK;
        r->found_at = i;
    }
    if (ext < 0) {
        r->found = FOUND_NONE;
    } else {
        __typeof__(&loaded[0]) l = UNCACHED(&loaded[ext]);
        const char *file = UNCACHED(l->file);
        for (u32 c = 0; c < FILE_CHARS - 1 && file[c]; c++)
            r->file[c] = file[c];
        r->file_bytes = l->file_bytes;
        r->file_sum = l->file_sum;
        u32 at = r->found == FOUND_PC ? r->r[15] : r->found == FOUND_LR ? r->r[14] : r->stack[r->found_at];
        r->offset = at - l->base;
    }
    r->sum = crash_sum(&r->kind, sizeof *r - 12, SUM_START);
    if (me == CORE_CPU)
        show(r);

    /* The COP leaves the screen to the CPU's interface task, which may be part way through sending Apple's screen
     * to the chip; crash_poll takes over there between events. If the CPU doesn't come, the COP
     * stops it and shows the crash itself. */
    *UNCACHED(&cop_crashed) = 1;
    u32 start = REG32(USEC_TIMER);
    while (!*UNCACHED(&cpu_took_over) && REG32(USEC_TIMER) - start < COP_WAIT_US)
        ;
    if (!*UNCACHED(&cpu_took_over)) {
        stop_all(me);
        show(r);
    }
    REG32(COP_CTL) = PROC_SLEEP;
    for (;;)
        ;
}

/* From the CPU's interface task at each event: shows the COP's crash. */
void crash_poll(void)
{
    if (!*UNCACHED(&cop_crashed))
        return;
    __asm__ volatile("mrs r0, cpsr\n\torr r0, r0, #0xc0\n\tmsr cpsr_c, r0" ::: "r0", "memory");
    *UNCACHED(&cpu_took_over) = 1;
    stop_all(CORE_CPU);
    show(UNCACHED(&sdram_record));
}

/* --- The next start --- */

static int external_power(void)
{
    u32 l = REG32(GPIOL_INPUT);
    return !(l & 0x08) || (l & 0x10);
}

static int valid(const struct record *r)
{
    return r->magic == RECORD_MAGIC && r->bytes == sizeof *r && r->sum == crash_sum(&r->kind, sizeof *r - 12, SUM_START) &&
           r->stack_words <= STACK_WORDS && !r->file[FILE_CHARS - 1];
}

static char *dec_to(char *p, u32 v)
{
    static const u32 pow10[] = {1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1};
    int started = 0;
    for (int i = 0; i < 10; i++) {
        char d = '0';
        while (v >= pow10[i]) {
            v -= pow10[i];
            d++;
        }
        if (d != '0' || started || i == 9) {
            *p++ = d;
            started = 1;
        }
    }
    *p = 0;
    return p;
}

static const char *mode_name(u32 cpsr)
{
    switch (cpsr & 0x1f) {
    case 0x10: return "usr";
    case 0x11: return "fiq";
    case 0x12: return "irq";
    case 0x13: return "svc";
    case 0x17: return "abt";
    case 0x1b: return "und";
    case 0x1f: return "sys";
    }
    return "?";
}

static const char *const REG_NAMES[16] = {"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
                                          "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};

/* The report, RainbOS\crash.txt. */
static u32 report(const struct record *r, const char *where)
{
    char *p = text;
    p = text_to(p, "RainbOS Video crash report, format 1\nfirmware: RainbOS " RAINBOS_VERSION ", core sum ");
    p = hex_to(p, r->core_sum);
    p = text_to(p, ", RetailOS 1.3\nfault: ");
    p = text_to(p, kind_name(r->kind));
    p = text_to(p, " at ");
    p = hex_to(p, r->r[15]);
    p = text_to(p, r->core == CORE_CPU ? " on the CPU, " : " on the COP, ");
    p = dec_to(p, r->us);
    p = text_to(p, " us after reset\nextension: ");
    if (r->found == FOUND_NONE) {
        p = text_to(p, "none: no extension's code holds the faulting address, the return address or the stack's first ");
        p = dec_to(p, SCAN_WORDS);
        p = text_to(p, " words; RainbOS or Apple's code faulted\n");
    } else {
        p = text_to(p, r->file);
        p = text_to(p, ", ");
        p = dec_to(p, r->file_bytes);
        p = text_to(p, " bytes, sum ");
        p = hex_to(p, r->file_sum);
        p = text_to(p, ", +");
        p = hex_to(p, r->offset);
        p = text_to(p, " in its block, found by ");
        p = text_to(p, r->found == FOUND_PC ? "the faulting address" : r->found == FOUND_LR ? "the return address" : "a stack word, ");
        if (r->found == FOUND_STACK) {
            p = text_to(p, "sp + ");
            p = hex_to(p, r->found_at * 4);
        }
        p = text_to(p, "\n");
    }
    p = text_to(p, "record: ");
    p = text_to(p, where);
    p = text_to(p, "\n");
    for (u32 i = 0; i < 16; i++) {
        p = text_to(p, REG_NAMES[i]);
        p = text_to(p, "=");
        p = hex_to(p, r->r[i]);
        p = text_to(p, (i & 3) == 3 ? "\n" : " ");
    }
    p = text_to(p, "cpsr=");
    p = hex_to(p, r->cpsr);
    p = text_to(p, " (");
    p = text_to(p, mode_name(r->cpsr));
    p = text_to(p, ")\nstack at ");
    p = hex_to(p, r->stack_at);
    p = text_to(p, ":\n");
    for (u32 i = 0; i < r->stack_words; i++) {
        p = hex_to(p, r->stack[i]);
        p = text_to(p, (i & 7) == 7 || i + 1 == r->stack_words ? "\n" : " ");
    }
    return (u32)(p - text);
}

static void write_file(const char *path, const char *data, u32 bytes)
{
    void *f = file_create(path);
    if (file_error(f))
        return;
    apple_write(f, data, bytes);
    apple_close(f);
}

static int read_file(const char *path, char *buf, u32 size)
{
    void *f = file_open(path, OPEN_READ);
    if (file_error(f))
        return -1;
    int n = apple_read(f, buf, size);
    apple_close(f);
    return n;
}

static char *crash_path(char *path, u32 n)
{
    char *p = text_to(path, CRASH_STEM);
    if (n)
        *p++ = (char)('0' + n);
    text_to(p, ".txt");
    return path;
}

/* crash.txt moves to crash1.txt and so on, up to KEPT_CRASHES, before a new report replaces it. Uses text. */
static void keep_earlier_crashes(void)
{
    char from[24], to[24];
    for (u32 n = KEPT_CRASHES; n > 0; n--) {
        int got = read_file(crash_path(from, n - 1), text, TEXT_BYTES);
        if (got >= 0)
            write_file(crash_path(to, n), text, (u32)got);
    }
}

static u32 parse_hex(const char **t)
{
    u32 v = 0;
    const char *p = *t;
    if (p[0] == '0' && p[1] == 'x')
        p += 2;
    for (;; p++) {
        u32 d = *p >= '0' && *p <= '9' ? (u32)(*p - '0') : *p >= 'a' && *p <= 'f' ? (u32)(*p - 'a' + 10) : 16;
        if (d == 16)
            break;
        v = v << 4 | d;
    }
    *t = p;
    return v;
}

static u32 parse_dec(const char **t)
{
    u32 v = 0;
    const char *p = *t;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (u32)(*p++ - '0');
    *t = p;
    return v;
}

static int same_file(const char *a, const char *b)
{
    for (u32 i = 0; i < FILE_CHARS - 1; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z')
            x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = (char)(y - 'A' + 'a');
        if (x != y)
            return 0;
        if (!x)
            return 1;
    }
    return 1;
}

/* skip.txt: a comment line, then a line a mark: the sum, the size and the file's name. */
static void read_marks(void)
{
    int n = read_file(SKIP_PATH, text, TEXT_BYTES - 1);
    if (n <= 0)
        return;
    text[n] = 0;
    for (const char *p = text; *p && n_marks < MAX_MARKS;) {
        if (*p == '0') {
            u32 sum = parse_hex(&p);
            if (*p == ' ')
                p++;
            u32 bytes = parse_dec(&p);
            if (*p == ' ')
                p++;
            u32 c = 0;
            while (*p && *p != '\n' && *p != '\r' && c < FILE_CHARS - 1)
                marks[n_marks].file[c++] = *p++;
            marks[n_marks].file[c] = 0;
            marks[n_marks].sum = sum;
            marks[n_marks].bytes = bytes;
            if (c)
                n_marks++;
        }
        while (*p && *p != '\n')
            p++;
        if (*p)
            p++;
    }
}

static void write_marks(void)
{
    char *p = text_to(text, "# RainbOS leaves these extensions out until their file changes: sum, bytes, file\n");
    for (u32 i = 0; i < n_marks; i++) {
        p = hex_to(p, marks[i].sum);
        p = text_to(p, " ");
        p = dec_to(p, marks[i].bytes);
        p = text_to(p, " ");
        p = text_to(p, marks[i].file);
        p = text_to(p, "\n");
    }
    write_file(SKIP_PATH, text, (u32)(p - text));
}

static void mark(const struct record *r)
{
    u32 i = 0;
    while (i < n_marks && !same_file(marks[i].file, r->file))
        i++;
    if (i == MAX_MARKS) {
        for (i = 1; i < MAX_MARKS; i++)
            marks[i - 1] = marks[i];
        i = MAX_MARKS - 1;
    } else if (i == n_marks) {
        n_marks++;
    }
    for (u32 c = 0; c < FILE_CHARS; c++)
        marks[i].file[c] = r->file[c];
    marks[i].bytes = r->file_bytes;
    marks[i].sum = r->file_sum;
}

/* At the parse driver, before the loader: writes the last start's crash record, if one survived, and reads the
 * marks. Writes nothing on external power, as the core's logs don't; the record then waits for a start on
 * battery, and its mark holds for this start only. */
void crash_boot(void (*log)(const char *))
{
    const struct record *r = UNCACHED(&sdram_record);
    const char *where = "SDRAM past the core's .bss";
    read_marks();
    if (!valid(r))
        return;
    int writing = !external_power();
    if (writing) {
        keep_earlier_crashes();
        u32 n = report(r, where);
        char path[24];
        write_file(crash_path(path, 0), text, n);
    }
    char *p = text_to(text, "crash: the last start stopped on ");
    p = text_to(p, kind_name(r->kind));
    p = text_to(p, " at ");
    p = hex_to(p, r->r[15]);
    if (r->found == FOUND_NONE) {
        text_to(p, " in RainbOS or Apple's code; no extension is left out");
    } else {
        p = text_to(p, " in ");
        p = text_to(p, r->file);
        text_to(p, ", which stays out until its file changes");
        mark(r);
    }
    log(text);
    log(writing ? "crash: the report is RainbOS\\crash.txt" : "crash: on external power; the report waits for a start on battery");
    if (writing) {
        if (r->found != FOUND_NONE)
            write_marks();
        UNCACHED(&sdram_record)->magic = 0;
    }
}

/* Whether the loader leaves this file out: a mark names it, with its size and sum. */
int crash_skipped(const char *file, u32 bytes, u32 sum)
{
    for (u32 i = 0; i < n_marks; i++)
        if (same_file(marks[i].file, file) && marks[i].bytes == bytes && marks[i].sum == sum)
            return 1;
    return 0;
}
