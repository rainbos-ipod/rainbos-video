/* RainbOS Video core: the RainbOS 4G core's safe start, heap report and extension loader, ported to RetailOS 1.3 on
 * the iPod Video 5G and 5.5G (ticket 0241). What differs from the 4G's core: files are C++ objects (files.h), a
 * folder is listed with an iterator, script function IDs start above 1.3's last, and the addresses and registers are
 * 1.3's (docs/research/video-core-address-map.md). The 4G core's fixes for Apple's bugs that 1.3 has are in build.py,
 * hooks.S, eq.c and now_playing.c (ticket 0242). The API past 1.0 comes later. */

#include "rainbos.h"
#include "files.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

#define REG32(a) (*(volatile u32 *)(a))

/* Folders, bound in apple.ld. */
extern void apple_dir_open(void *iterator, const char *path, int recurse, int volume);
extern int apple_dir_next(void *iterator, void *name, u8 *flag);
extern void apple_dir_end(void *iterator);
extern void apple_string_free(void *string);
extern u8 apple_string_vtable[];
extern void *apple_alloc(u32 bytes, int how);
extern void apple_free(void *block);
extern u32 *apple_new_function(u32 parent, rainbos_function entry, u32 nargs, u32 flags, u32 scope, u32 tagged_id);

/* crash.c */
extern void crash_boot(void (*log)(const char *));
extern void crash_poll(void);
extern void crash_loaded(u32 base, u32 bytes, const char *file, u32 file_bytes, u32 file_sum);
extern int crash_skipped(const char *file, u32 bytes, u32 sum);
extern u32 crash_sum(const void *data, u32 bytes, u32 sum);
#define CRASH_SUM_START 2166136261u

/* eq.c */
extern int core_eq_fast_init(void);

/* hooks.S */
extern void core_sync_code(void);
extern const u32 ext_trampoline[], ext_trampoline_end[], ext_trampoline_displaced[], ext_trampoline_return[],
    ext_trampoline_handler[];

/* Apple's heap object, which the allocator 0x11ca20 reaches through the word at 0x1081da00 and 0xc2e0c makes at
 * 0x10870154: free bytes at + 0, used at + 4, allocations at + 8 (R: iPod5.5Firm gives the layout; the address is V). */
#define HEAP_OBJECT 0x10870154
#define HEAP_FREE (HEAP_OBJECT + 0)
#define HEAP_USED (HEAP_OBJECT + 4)
#define HEAP_ALLOCS (HEAP_OBJECT + 8)

/* The click wheel driver's held buttons, as the wheel's interrupt 0x281350 keeps them: Select 1, Next 2, Previous 4,
 * Play 8, Menu 0x10, the same bits as on 3.1.1 (V in rainbow-emu: 0x18 with Menu and Play held). Packets come only
 * when a button changes, so a button held steadily from the reset never reaches them. */
#define BUTTONS 0x1081d9b8
#define BUTTON_PLAY 0x08
#define BUTTON_MENU 0x10
/* Menu and Play: Menu+Select resets and Select+Play enters disk mode, so this collides with neither. */
#define SAFE_BOOT_COMBO (BUTTON_MENU | BUTTON_PLAY)
/* The click wheel controller, the same on the PP5022 as on the 4G's PP5020 (R: Rockbox; 1.3 sends the same command
 * 0x8000023a at 0x2813b8). +0: control, bit 31 sends +0x20, bits 29 and 30 re-arm it after a packet. +4: status, bit
 * 31 busy sending, bit 26 a packet waits at +0x40, and writing bits 26 and 27 takes it. Command 0x8000023a asks for the
 * buttons held now; the reply reads 0x8000023a in bit 31 and bits 0 to 15, with the buttons in bits 16 to 20. GPIO B7
 * and B4 carry the command while it sends. */
#define WHEEL 0x7000c100
#define WHEEL_STATUS 0x7000c104
#define WHEEL_COMMAND 0x7000c120
#define WHEEL_DATA 0x7000c140
#define WHEEL_SEND 0x80000000u
#define WHEEL_REARM 0x60000000u
#define WHEEL_BUSY 0x80000000u
#define WHEEL_READY 0x04000000u
#define WHEEL_TAKE 0x0c000000u
#define WHEEL_ASK_BUTTONS 0x8000023au
#define WHEEL_REPLY_MASK 0x8000ffffu
#define WHEEL_WAIT_US 1500
#define WHEEL_NO_REPLY 0xffffffffu
#define GPIOB_ENABLE 0x6000d004
#define GPIOB_OUTPUT_EN 0x6000d014
#define GPIOB_OUTPUT_VAL 0x6000d024

#define USEC_TIMER 0x60005010
/* GPIO L3 is low on FireWire or charger power and L4 high on USB power (R: iPod5.5Firm and Rockbox's power-ipod.c). */
#define GPIOL_INPUT 0x6000d13c
/* Device enable, bit 25 the IDE controller, and the I2S controller's transmit FIFO, as on the 4G (R: Rockbox's
 * pp5020.h serves the PP5022; iPod5.5Firm uses DEV_EN bit 25 on the 5.5G). */
#define DEV_EN 0x6000600c
#define DEV_IDE 0x02000000
#define IIS_CONFIG 0x70002800
#define IIS_TX_ON 0x20000000

static const char HELLO_PATH[] = "RainbOS\\hello.txt";
static const char REPORT_PATH[] = "RainbOS\\heap.txt";
static const char EXT_DIR[] = "RainbOS\\ext";
static const char LOAD_PATH[] = "RainbOS\\load.txt";
#define KEPT_BOOTS 4

/* Code runs from the alias at 0; the core writes through the window at 0x10000000, where Apple keeps its data. */
#define RAM_WINDOW 0x10000000u
#define ALIAS(p) ((u32)(p) & ~RAM_WINDOW)
#define WORD_AT(offset) ((volatile u32 *)((offset) | RAM_WINDOW))

/* The script engine's global scope (V: the lookup 0xd6220 reads it at [0x108c8788 + 0x84]). */
#define GLOBAL_SCOPE (*(volatile u32 *)0x108c880c)
/* Extension functions take global IDs from here. 1.3's TCmd program uses 3961 to 5009 and its natives 5010 to 5092
 * (V: the lookup's ranges read in rainbow-emu, 5010 to 5093 exclusive), so RainbOS starts at 5120. */
#define FIRST_EXT_ID 0x1400
#define MAX_FUNCTIONS 64

/* The container rainbos-tools' build_ext.py writes. */
#define RBX_MAGIC 0x31584252u
#define RBX_VERSION_MAGIC 0x56584252u
#define RBX_HOOK_BYTES 36
#define RBX_SITE_NAME 24
#define MAX_IMAGE_BYTES 0x100000
#define MAX_BSS_BYTES 0x100000
#define MAX_HOOKS 64
#define RBX_NAME_BYTES 20
#define MAX_EXTENSIONS 24
#define LOG_BYTES 4096
#define NAME_BYTES 193
/* The iterator apple_dir_open fills, 0x44 bytes. */
#define DIR_ITERATOR_WORDS 17

#define LINE 512
#define REPORT_BYTES (LINE * 72)
/* Sample every 10 s for the first minute, then every minute. */
#define TICK_MS 10000
#define TICKS_EARLY 6
#define TICKS_LATER 6
/* The interface task's stack holds the boot hook's frame; an event hook further than this from it is another
 * task, whose stack may be too small for the file layer. */
#define SAME_TASK_BYTES 0x10000

/* Initialised data is reloaded with the image at every boot; .bss is not, so the first hook zeroes it. */
__attribute__((section(".data"))) static u32 bss_ready = 0;
extern u8 __bss_start[], __bss_end[], __image_start[], __image_end[];

static struct {
    u32 booted;
    u32 imported;
    u32 ticks;
    u32 countdown;
    u32 last_tick_ms;
    u32 write_due;
    u32 task_sp;
    u32 len;
    u32 header_len;
    u32 last_start;
    u32 dirty;
    u32 write_errors;
    int last_error;
    u32 last_us;
    u32 wraps;
    u32 safe_boot;
} state;
static char report[REPORT_BYTES];
static char line[LINE];
static u32 line_len;

/* The script engine reads these from whatever task looks a global up: each entry is stored before the count that
 * publishes it. */
static rainbos_function functions[MAX_FUNCTIONS];
static u32 n_functions;
/* Every extension loaded: its file, its ID, where its block is and what the block holds. */
static struct {
    char file[NAME_BYTES];
    char id[RBX_NAME_BYTES + 1];
    u32 base, image, bss, trampolines, block, block_bytes;
} exts[MAX_EXTENSIONS];
static u32 n_exts;
/* Every site an extension has hooked, and the extension that hooked it, an index into exts. */
static struct {
    u32 address, ext;
} hooked[MAX_HOOKS];
static u32 n_hooked;
static char load_log[LOG_BYTES];
static u32 load_len;
static u32 load_dirty;

/* clang may turn loops into calls to these, and there is no C library. */
void *memset(void *d, int c, unsigned n)
{
    volatile u8 *p = d;
    while (n--)
        *p++ = (u8)c;
    return d;
}

void *memcpy(void *d, const void *src, unsigned n)
{
    volatile u8 *p = d;
    const u8 *q = src;
    while (n--)
        *p++ = *q++;
    return d;
}

static void init(void)
{
    if (bss_ready)
        return;
    memset(__bss_start, 0, (unsigned)(__bss_end - __bss_start));
    bss_ready = 1;
}

static void put(const char *t)
{
    while (*t && line_len < LINE)
        line[line_len++] = *t++;
}

static void put_char(char c)
{
    if (line_len < LINE)
        line[line_len++] = c;
}

static void put_dec(u32 v)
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
            put_char(d);
            started = 1;
        }
    }
}

static void put_hex(u32 v)
{
    put("0x");
    int started = 0;
    for (int shift = 28; shift >= 0; shift -= 4) {
        u32 n = (v >> shift) & 0xf;
        if (n || started || shift == 0) {
            put_char("0123456789abcdef"[n]);
            started = 1;
        }
    }
}

static void put_kv(const char *key, u32 v)
{
    put(key);
    put_dec(v);
    put_char(' ');
}

static void put_signed(int v)
{
    if (v < 0)
        put_char('-');
    put_dec(v < 0 ? -(u32)v : (u32)v);
}

/* Ends the line and adds it to the report. Once the report has no room for a line of LINE bytes, each new sample
 * replaces the last one, which began where there was that room. */
static void end_line(void)
{
    if (line_len > LINE - 1)
        line_len = LINE - 1;
    line[line_len++] = '\n';
    if (state.len + LINE > REPORT_BYTES && state.last_start >= state.header_len)
        state.len = state.last_start;
    if (state.len + line_len > REPORT_BYTES) {
        line_len = 0;
        return;
    }
    state.last_start = state.len;
    for (u32 i = 0; i < line_len; i++)
        report[state.len++] = line[i];
    line_len = 0;
    state.dirty = 1;
}

/* Milliseconds since reset. The microsecond timer wraps every 71.6 minutes; the interface task calls this several
 * times a second, often enough to count every wrap. */
static u32 uptime_ms(void)
{
    u32 us = REG32(USEC_TIMER), ms = 0;
    if (us < state.last_us)
        state.wraps++;
    state.last_us = us;
    for (int b = 22; b >= 0; b--)
        if (us >= 1000u << b) {
            us -= 1000u << b;
            ms += 1u << b;
        }
    return state.wraps * 4294967u + ms;
}

/* Whether a write would power the disk on during playback, which would make the interface task wait for a spin-up. */
static int write_would_wake_disk_in_playback(void)
{
    return !(REG32(DEV_EN) & DEV_IDE) && (REG32(IIS_CONFIG) & IIS_TX_ON);
}

static int external_power(void)
{
    u32 l = REG32(GPIOL_INPUT);
    return !(l & 0x08) || (l & 0x10);
}

static void sample(const char *event)
{
    put("event=");
    put(event);
    put_char(' ');
    put_kv("ms=", uptime_ms());
    put_kv("free=", REG32(HEAP_FREE));
    put_kv("used=", REG32(HEAP_USED));
    put_kv("allocs=", REG32(HEAP_ALLOCS));
    put_kv("write_errors=", state.write_errors);
    put("last_error=");
    put_signed(state.last_error);
    put_char(' ');
    u32 total = 0;
    for (u32 i = 0; i < n_exts; i++)
        total += exts[i].block_bytes;
    put_kv("rainbos_heap=", total);
    end_line();
}

/* Writes a whole file: opens it for writing, writes the bytes, and closes it. Returns the bytes written or a
 * negative error. */
static int write_file(const char *path, const void *data, u32 bytes)
{
    void *f = file_create(path);
    int error = file_error(f);
    if (error)
        return error;
    int n = apple_write(f, data, bytes);
    apple_close(f);
    return n;
}

static int read_file(const char *path, void *buf, u32 size)
{
    void *f = file_open(path, OPEN_READ);
    int error = file_error(f);
    if (error)
        return error;
    int n = apple_read(f, buf, size);
    apple_close(f);
    return n;
}

static void write_report(void)
{
    if (!state.dirty || external_power())
        return;
    int n = write_file(REPORT_PATH, report, state.len);
    if (n == (int)state.len) {
        state.dirty = 0;
    } else {
        state.write_errors++;
        state.last_error = n;
    }
}

static void read_hello(void)
{
    static char buf[64];
    put("read ");
    put(HELLO_PATH);
    put(": ");
    int n = read_file(HELLO_PATH, buf, sizeof buf);
    if (n < 0) {
        put("error ");
        put_signed(n);
        end_line();
        return;
    }
    put_dec(n);
    put(" bytes \"");
    for (int i = 0; i < n && i < 48; i++)
        put_char(buf[i] >= 0x20 && buf[i] < 0x7f ? buf[i] : '.');
    put_char('"');
    end_line();
}

static u32 stack_here(void)
{
    u32 sp;
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    return sp;
}

/* Turns IRQ and FIQ off and returns the flags to give irq_restore. */
static u32 irq_off(void)
{
    u32 cpsr, off;
    __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0xc0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(off)::"memory");
    return cpsr;
}

static void irq_restore(u32 cpsr) { __asm__ volatile("msr cpsr_c, %0" ::"r"(cpsr) : "memory"); }

static int waited(u32 start) { return REG32(USEC_TIMER) - start >= WHEEL_WAIT_US; }

/* Asks the click wheel for the buttons held now, or returns WHEEL_NO_REPLY. With interrupts off, it sends
 * 0x8000023a, waits at most 1.5 ms for the command to go and 1.5 ms for the reply, and takes the reply as Apple's
 * interrupt would. A packet that is not the reply stays waiting for Apple's interrupt. */
static u32 wheel_buttons_now(void)
{
    u32 cpsr = irq_off(), buttons = WHEEL_NO_REPLY;
    REG32(GPIOB_ENABLE) &= ~0x80u;
    REG32(WHEEL_STATUS) |= WHEEL_TAKE;
    REG32(WHEEL_COMMAND) = WHEEL_ASK_BUTTONS;
    REG32(WHEEL) |= WHEEL_SEND;
    REG32(GPIOB_OUTPUT_VAL) &= ~0x10u;
    REG32(GPIOB_OUTPUT_EN) |= 0x10u;
    u32 start = REG32(USEC_TIMER);
    while ((REG32(WHEEL_STATUS) & WHEEL_BUSY) && !waited(start))
        ;
    REG32(WHEEL) &= ~WHEEL_SEND;
    REG32(GPIOB_ENABLE) |= 0x80u;
    REG32(GPIOB_OUTPUT_VAL) |= 0x10u;
    REG32(GPIOB_OUTPUT_EN) &= ~0x10u;
    if (!(REG32(WHEEL_STATUS) & WHEEL_READY))
        REG32(WHEEL_STATUS) |= WHEEL_TAKE;
    REG32(WHEEL) |= WHEEL_REARM;
    start = REG32(USEC_TIMER);
    while (!(REG32(WHEEL_STATUS) & WHEEL_READY) && !waited(start))
        ;
    if (REG32(WHEEL_STATUS) & WHEEL_READY) {
        u32 data = REG32(WHEEL_DATA);
        if ((data & WHEEL_REPLY_MASK) == WHEEL_ASK_BUTTONS) {
            buttons = (data >> 16) & 0x1f;
            REG32(WHEEL_STATUS) |= WHEEL_READY;
            REG32(WHEEL) |= WHEEL_REARM;
        }
    }
    irq_restore(cpsr);
    return buttons;
}

static int combo(u32 buttons) { return (buttons & SAFE_BOOT_COMBO) == SAFE_BOOT_COMBO; }

static void boot(void)
{
    u32 driver = REG32(BUTTONS) & 0x1f, wheel = wheel_buttons_now();
    int replied = wheel != WHEEL_NO_REPLY;
    state.booted = 1;
    state.safe_boot = combo(driver) || (replied && combo(wheel));
    state.task_sp = stack_here();
    put("RainbOS Video core heap report, format 1");
    end_line();
    put(state.safe_boot ? "safe boot: held" : "safe boot: not held");
    put(" (buttons ");
    put_hex(replied ? driver | wheel : driver);
    put(", wheel ");
    if (replied)
        put_hex(wheel);
    else
        put("no reply");
    put(", driver ");
    put_hex(driver);
    put(", Menu+Play, read at the database load)");
    end_line();
    put("power: ");
    put(external_power() ? "external" : "battery");
    put(" (gpio l ");
    put_hex(REG32(GPIOL_INPUT));
    put(")");
    end_line();
    read_hello();
    state.header_len = state.len;
}

static void put_version(u32 major, u32 minor)
{
    put_dec(major);
    put_char('.');
    put_dec(minor);
}

/* The load log, RainbOS\load.txt: what the loader loaded or refused, and what extensions log. */
static void log_text(const char *t)
{
    while (*t && load_len < LOG_BYTES - 1)
        load_log[load_len++] = *t++;
    load_dirty = 1;
}

static void end_log(void)
{
    line[line_len < LINE ? line_len : LINE - 1] = 0;
    log_text(line);
    log_text("\n");
    line_len = 0;
}

static void write_load_log(void)
{
    if (!load_dirty || external_power())
        return;
    if (write_file(LOAD_PATH, load_log, load_len) == (int)load_len)
        load_dirty = 0;
}

static void api_log(const char *text)
{
    log_text(text);
    log_text("\n");
}

static unsigned api_register_function(rainbos_function fn)
{
    u32 n = n_functions;
    if (n == MAX_FUNCTIONS)
        return 0;
    functions[n] = fn;
    __asm__ volatile("" ::: "memory");
    n_functions = n + 1;
    return FIRST_EXT_ID + n;
}

static int api_patch_word(u32 offset, u32 expect, u32 value)
{
    volatile u32 *w = WORD_AT(offset);
    if (*w != expect) {
        put("refuse patch at ");
        put_hex(offset);
        put(": holds ");
        put_hex(*w);
        put(", not ");
        put_hex(expect);
        end_log();
        return -1;
    }
    *w = value;
    core_sync_code();
    return 0;
}

/* The entries past 1.0 live in their own files; api_stubs.c has a weak stand-in for each until it is written. */
extern unsigned core_register_string(const char *text);
extern int core_add_menu_item(unsigned menu, u32 after, u32 action, unsigned label);
extern unsigned core_register_value(rainbos_value value);
extern int core_add_setting(unsigned after, u32 action, unsigned label, unsigned value);
extern int core_open_list(const struct rainbos_list *list);
extern void core_redraw_row(unsigned row);
extern void core_close_list(void);
extern void *core_alloc(u32 bytes);
extern void core_free(void *block);
extern int core_replace_resource(u32 type, int id, const void *stock, const void *data);
extern int core_add_audio(unsigned order, rainbos_audio stage);
extern int core_on_unmount(void (*fn)(void));
extern int core_add_option(unsigned order, const struct rainbos_option *option);

/* The extension whose image holds the code address at, or -1: memory.c counts heap against it. */
int core_ext_at(u32 at)
{
    for (u32 i = 0; i < n_exts; i++)
        if (ALIAS(at) - exts[i].base < exts[i].image)
            return (int)i;
    return -1;
}

/* Global IDs the core's own files answer, past the extensions' (list.c); weak in api_stubs.c. */
extern u32 core_own_function(u32 id);
/* strings.c: the menus may be built from here on. */
extern void core_extensions_loaded(void);

/* A line in RainbOS\load.txt, for the core's other files. */
void core_log_line(const char *line)
{
    api_log(line);
}

static const struct rainbos_api api = {
    RAINBOS_API_MAJOR, RAINBOS_API_MINOR, api_log, api_register_function, api_patch_word,
    core_register_string, core_add_menu_item, core_register_value, core_add_setting,
    core_open_list, core_redraw_row, core_close_list, core_alloc, core_free, core_replace_resource, core_add_audio,
    core_on_unmount, core_add_option,
};

/* Called from hook_lookup for every global ID the script engine does not know. This builds a function object per
 * lookup, with the constructor 1.3's script engine uses for function objects (0xcf288, the same shape as 3.1.1's
 * 0x12e894), and the lookup stores it in the caller's slot. The script engine looks globals up from early in boot,
 * so this may be the first hook to run. */
u32 core_function_object(u32 id)
{
    init();
    u32 n = id - FIRST_EXT_ID;
    if (n >= *(volatile u32 *)&n_functions)
        return core_own_function(id);
    return (u32)apple_new_function(0, functions[n], 0, 0, GLOBAL_SCOPE, RAINBOS_TAG_ID(id));
}

struct rbx_header {
    u32 magic;
    u16 major, minor;
    u32 image, bss, init, n_hooks, n_relocs;
    char name[20];
};

struct rbx_version {
    u32 magic;
    u16 major, minor;
};

struct rbx_hook {
    char site[RBX_SITE_NAME];
    u32 address, expect, handler;
};

static void put_site(const struct rbx_hook *h)
{
    char site[RBX_SITE_NAME + 1];
    memcpy(site, h->site, RBX_SITE_NAME);
    site[RBX_SITE_NAME] = 0;
    put(site);
    put(" at ");
    put_hex(h->address);
}

/* Starts a refusal's log line with its reason, one of a fixed list: damaged, api, duplicate, taken, differs,
 * memory or crashed. The detail follows. */
static void refuse(const char *name, const char *reason)
{
    put("refuse ");
    put(name);
    put(": ");
    put(reason);
    put(": ");
}

/* Whether word, at site, is a branch, with or without link, into the core's image: a site the core holds. */
static int core_branch(u32 site, u32 word)
{
    if ((word & 0xfe000000u) != 0xea000000u)
        return 0;
    u32 target = site + 8 + ((u32)((int)(word << 8) >> 6));
    return target >= (u32)__image_start && target < (u32)__image_end;
}

static int in_image(u32 offset, u32 image)
{
    return !(offset & 3) && offset < image && image - offset >= 4;
}

static int sane_header(const struct rbx_header *h)
{
    return h->n_hooks <= MAX_HOOKS && h->image <= MAX_IMAGE_BYTES && !(h->image & 3) && h->bss <= MAX_BSS_BYTES &&
           h->n_relocs <= h->image / 4 && in_image(h->init, h->image);
}

static int bad_tables(const struct rbx_header *h, const struct rbx_hook *hooks, const u32 *relocs)
{
    for (u32 i = 0; i < h->n_relocs; i++)
        if (!in_image(relocs[i], h->image)) {
            put("a relocation outside the image");
            return 1;
        }
    for (u32 i = 0; i < h->n_hooks; i++) {
        if (!in_image(hooks[i].handler, h->image)) {
            put("a hook handler outside the image");
            return 1;
        }
        for (u32 j = 0; j < i; j++)
            if (hooks[j].address == hooks[i].address) {
                put("two hooks at ");
                put_site(&hooks[i]);
                return 1;
            }
    }
    return 0;
}

static const char *owner_of(u32 address)
{
    for (u32 i = 0; i < n_hooked; i++)
        if (hooked[i].address == address)
            return exts[hooked[i].ext].file;
    return 0;
}

static int loaded_id(const char *id)
{
    for (u32 i = 0; i < n_exts; i++) {
        u32 c = 0;
        while (c < RBX_NAME_BYTES && exts[i].id[c] == id[c] && id[c])
            c++;
        if (c == RBX_NAME_BYTES || exts[i].id[c] == id[c])
            return (int)i;
    }
    return -1;
}

/* Loads one container: checks its header, its tables, its API version, and that every hook site is free and holds
 * the instruction it expects; copies the image into the heap and relocates it, builds a trampoline for each hook,
 * calls the extension's init, and then points each site at its trampoline. A refused extension changes nothing.
 * The file comes from a volume any computer can write, so nothing in it is trusted. */
static void load_extension(const char *name)
{
    static char path[sizeof EXT_DIR + NAME_BYTES];
    struct rbx_header h;
    u32 n = 0;
    for (const char *p = EXT_DIR; *p;)
        path[n++] = *p++;
    path[n++] = '\\';
    for (const char *p = name; *p && n < sizeof path - 1;)
        path[n++] = *p++;
    path[n] = 0;

    void *f = file_open(path, OPEN_READ);
    int error = file_error(f);
    if (error) {
        refuse(name, "damaged");
        put("open error ");
        put_signed(error);
        end_log();
        return;
    }
    if (apple_read(f, &h, sizeof h) != (int)sizeof h || h.magic != RBX_MAGIC) {
        apple_close(f);
        refuse(name, "damaged");
        put("not a RainbOS extension");
        end_log();
        return;
    }
    if (h.major != RAINBOS_API_MAJOR || h.minor > RAINBOS_API_MINOR) {
        apple_close(f);
        refuse(name, "api");
        put("built for API ");
        put_version(h.major, h.minor);
        put(", the core has ");
        put_version(RAINBOS_API_MAJOR, RAINBOS_API_MINOR);
        end_log();
        return;
    }
    if (!sane_header(&h)) {
        apple_close(f);
        refuse(name, "damaged");
        put("its header gives sizes the loader does not accept");
        end_log();
        return;
    }
    char id[RBX_NAME_BYTES + 1];
    memcpy(id, h.name, RBX_NAME_BYTES);
    id[RBX_NAME_BYTES] = 0;
    int twin = loaded_id(id);
    if (twin >= 0) {
        apple_close(f);
        refuse(name, "duplicate");
        put(id);
        put(" is loaded from ");
        put(exts[twin].file);
        end_log();
        return;
    }
    if (h.n_hooks > MAX_HOOKS - n_hooked || n_exts == MAX_EXTENSIONS) {
        apple_close(f);
        refuse(name, "memory");
        if (n_exts == MAX_EXTENSIONS) {
            put("the core's table of ");
            put_dec(MAX_EXTENSIONS);
            put(" extensions is full");
        } else {
            put_dec(h.n_hooks);
            put(" hooks, and the core's table has ");
            put_dec(MAX_HOOKS - n_hooked);
            put(" left");
        }
        end_log();
        return;
    }
    u32 rest = h.n_hooks * RBX_HOOK_BYTES + h.n_relocs * 4 + h.image;
    u8 *file = apple_alloc(rest, 2);
    int got = file ? apple_read(f, file, rest) : 0;
    struct rbx_version version = {0};
    if (got != (int)rest || apple_read(f, &version, sizeof version) != (int)sizeof version)
        version.magic = 0;
    apple_close(f);
    if (got != (int)rest) {
        if (file)
            apple_free(file);
        refuse(name, file ? "damaged" : "memory");
        put(file ? "the file is shorter than its header says, " : "out of memory for ");
        put_dec(rest + (file ? sizeof h : 0));
        put(" bytes");
        end_log();
        return;
    }
    u32 file_bytes = sizeof h + rest, file_sum = crash_sum(file, rest, crash_sum(&h, sizeof h, CRASH_SUM_START));
    if (version.magic == RBX_VERSION_MAGIC) {
        file_bytes += sizeof version;
        file_sum = crash_sum(&version, sizeof version, file_sum);
    }
    if (crash_skipped(name, file_bytes, file_sum)) {
        apple_free(file);
        refuse(name, "crashed");
        put("it crashed the player (RainbOS\\crash.txt); a changed file loads again");
        end_log();
        return;
    }
    const struct rbx_hook *hooks = (const struct rbx_hook *)file;
    const u32 *relocs = (const u32 *)(file + h.n_hooks * RBX_HOOK_BYTES);
    const u8 *image = file + h.n_hooks * RBX_HOOK_BYTES + h.n_relocs * 4;
    refuse(name, "damaged");
    if (bad_tables(&h, hooks, relocs)) {
        end_log();
        apple_free(file);
        return;
    }
    line_len = 0;
    for (u32 i = 0; i < h.n_hooks; i++) {
        const char *owner = owner_of(hooks[i].address);
        u32 now = *WORD_AT(hooks[i].address);
        int core = !owner && now != hooks[i].expect && core_branch(hooks[i].address, now);
        if (owner || core || now != hooks[i].expect) {
            refuse(name, owner || core ? "taken" : "differs");
            put_site(&hooks[i]);
            if (owner || core) {
                put(" is taken by ");
                put(owner ? owner : "the core");
            } else {
                put(" holds ");
                put_hex(now);
                put(", not ");
                put_hex(hooks[i].expect);
            }
            end_log();
            apple_free(file);
            return;
        }
    }

    u32 tramp_words = (u32)(ext_trampoline_end - ext_trampoline);
    u32 bytes = h.image + h.bss + h.n_hooks * tramp_words * 4;
    u8 *block = apple_alloc(bytes, 2);
    if (!block) {
        apple_free(file);
        refuse(name, "memory");
        put("out of memory for ");
        put_dec(bytes);
        put(" bytes");
        end_log();
        return;
    }
    u32 base = ALIAS(block);
    memcpy(block, image, h.image);
    memset(block + h.image, 0, h.bss);
    for (u32 i = 0; i < h.n_relocs; i++)
        *(u32 *)(block + relocs[i]) += base;
    u32 *tramps = (u32 *)(block + h.image + h.bss);
    for (u32 i = 0; i < h.n_hooks; i++) {
        u32 *t = tramps + i * tramp_words;
        memcpy(t, ext_trampoline, tramp_words * 4);
        t[ext_trampoline_displaced - ext_trampoline] = hooks[i].expect;
        t[ext_trampoline_return - ext_trampoline] = hooks[i].address + 4;
        t[ext_trampoline_handler - ext_trampoline] = base + hooks[i].handler;
    }
    put("load ");
    put(name);
    if (version.magic == RBX_VERSION_MAGIC) {
        put(" version ");
        put_version(version.major, version.minor);
    }
    put(": API ");
    put_version(h.major, h.minor);
    put(", ");
    put_dec(h.n_hooks);
    put(h.n_hooks == 1 ? " hook, " : " hooks, ");
    put_dec(bytes);
    put(" bytes at ");
    put_hex((u32)block);
    end_log();

    u32 me = n_exts;
    for (u32 c = 0; c < NAME_BYTES; c++)
        if (!(exts[me].file[c] = name[c]))
            break;
    memcpy(exts[me].id, id, sizeof id);
    exts[me].base = base;
    exts[me].image = h.image;
    exts[me].bss = h.bss;
    exts[me].trampolines = bytes - h.image - h.bss;
    exts[me].block = (u32)block;
    exts[me].block_bytes = bytes;
    n_exts = me + 1;
    crash_loaded(base, bytes, exts[me].file, file_bytes, file_sum);

    core_sync_code();
    ((void (*)(const struct rainbos_api *))(base + h.init))(&api);
    for (u32 i = 0; i < h.n_hooks; i++) {
        u32 site = hooks[i].address, tramp = ALIAS(tramps + i * tramp_words);
        *WORD_AT(site) = 0xea000000 | (((tramp - (site + 8)) >> 2) & 0xffffff);
        hooked[n_hooked].address = site;
        hooked[n_hooked].ext = me;
        n_hooked++;
        put("hook ");
        put_site(&hooks[i]);
        end_log();
    }
    apple_free(file);
    core_sync_code();
}

static int is_extension(const char *name)
{
    u32 n = 0;
    while (name[n])
        n++;
    if (n < 5)
        return 0;
    const char *ext = name + n - 4;
    return ext[0] == '.' && (ext[1] | 0x20) == 'r' && (ext[2] | 0x20) == 'b' && (ext[3] | 0x20) == 'x';
}

/* The last part of a name the iterator gives, after any separator. */
static const char *base_name(const char *name)
{
    const char *last = name;
    for (const char *p = name; *p; p++)
        if (*p == '\\' || *p == '/')
            last = p + 1;
    return last;
}

/* Loads every .rbx file in RainbOS\ext, in the order the folder lists them. 1.3 lists a folder with an iterator,
 * which gives each name as a string object whose text is a heap copy; the names are copied out first, so that no
 * folder is open while the loader reads files. */
static void load_extensions(void)
{
    static u32 iterator[DIR_ITERATOR_WORDS];
    static char names[MAX_EXTENSIONS][NAME_BYTES];
    struct {
        void *vtable;
        const char *text;
    } name = {apple_string_vtable, 0};
    u8 flag = 0;
    u32 found = 0;
    put("RainbOS Video loader, API ");
    put_version(RAINBOS_API_MAJOR, RAINBOS_API_MINOR);
    end_log();
    if (state.safe_boot) {
        put("safe boot: held, no extensions loaded");
        end_log();
        return;
    }
    apple_dir_open(iterator, EXT_DIR, 0, DATA_VOLUME);
    while (apple_dir_next(iterator, &name, &flag)) {
        const char *text = name.text ? base_name(name.text) : "";
        if (!is_extension(text))
            continue;
        if (found == MAX_EXTENSIONS) {
            put("refuse ");
            put(text);
            put(": memory: the core's table of ");
            put_dec(MAX_EXTENSIONS);
            put(" extensions is full");
            end_log();
            continue;
        }
        u32 c = 0;
        for (; text[c] && c < NAME_BYTES - 1; c++)
            names[found][c] = text[c];
        names[found++][c] = 0;
    }
    apple_dir_end(iterator);
    apple_string_free(&name);
    if (!found) {
        put("no extensions in ");
        put(EXT_DIR);
        end_log();
    }
    for (u32 i = 0; i < found; i++)
        load_extension(names[i]);
}

static void report_memory(void)
{
    put("core: image=");
    put_dec((u32)(__image_end - __image_start));
    put(" bss=");
    put_dec((u32)(__bss_end - __bss_start));
    put(" at=");
    put_hex((u32)__image_start);
    put(" where=static, after Apple's image, outside the heap");
    end_line();
    for (u32 i = 0; i < n_exts; i++) {
        put("ext ");
        put(exts[i].file);
        put(": id=");
        put(exts[i].id);
        put(" image=");
        put_dec(exts[i].image);
        put(" bss=");
        put_dec(exts[i].bss);
        put(" trampolines=");
        put_dec(exts[i].trampolines);
        put(" block=");
        put_dec(exts[i].block_bytes);
        put(" at=");
        put_hex(exts[i].block);
        end_line();
    }
    state.header_len = state.len;
}

/* RainbOS\<stem><n>.txt, or RainbOS\<stem>.txt for 0. */
static const char *kept_path(char *path, const char *stem, u32 n)
{
    u32 at = 0;
    for (const char *p = "RainbOS\\"; *p;)
        path[at++] = *p++;
    for (const char *p = stem; *p;)
        path[at++] = *p++;
    if (n)
        path[at++] = (char)('0' + n);
    for (const char *p = ".txt"; *p;)
        path[at++] = *p++;
    path[at] = 0;
    return path;
}

/* Moves the earlier boots' logs one step along the chain before this boot rewrites heap.txt and load.txt. */
static void keep_earlier_boots(void)
{
    static const char *const stems[] = {"heap", "load"};
    char from[24], to[24];
    if (external_power())
        return;
    char *buf = apple_alloc(REPORT_BYTES, 2);
    if (!buf)
        return;
    for (u32 s = 0; s < 2; s++)
        for (u32 n = KEPT_BOOTS; n > 0; n--) {
            int got = read_file(kept_path(from, stems[s], n - 1), buf, REPORT_BYTES);
            if (got >= 0)
                write_file(kept_path(to, stems[s], n), buf, (u32)got);
        }
    apple_free(buf);
}

/* The database load starts: the volume is mounted. Runs once a boot, though the load runs again after a sync. */
void core_boot(void)
{
    init();
    if (state.booted)
        return;
    boot();
    if (!core_eq_fast_init())
        api_log("eq: fast RAM at 0x40000214 does not hold the core's filter passes; the EQ runs them from SDRAM");
    crash_boot(api_log);
    load_extensions();
    core_extensions_loaded();
    report_memory();
    sample("boot");
    keep_earlier_boots();
    write_report();
    write_load_log();
}

#ifndef RAINBOS_VERSION
#define RAINBOS_VERSION "dev"
#endif

/* Called from hook_about_version with Apple's version, "1.3", formatted in its buffer of 100 bytes; replaces it with
 * "RainbOS <version>", or "RainbOS safe" after a safe boot. */
void core_about_version(char *text)
{
    static const char version[] = "RainbOS " RAINBOS_VERSION;
    static const char safe[] = "RainbOS safe";
    init();
    const char *row = state.safe_boot ? safe : version;
    u32 i = 0;
    do
        text[i] = row[i];
    while (row[i++]);
}

void core_import(void)
{
    init();
    if (state.imported)
        return;
    state.imported = 1;
    sample("import");
}

/* Every event the interface task receives. Samples every TICK_MS and writes then, or during playback with the disk
 * off at the first event after that finds the disk on or the music stopped. Only from the task whose stack the
 * database load ran on. */
void core_event(void)
{
    crash_poll();
    init();
    if (!state.booted)
        return;
    u32 sp = stack_here();
    if (sp > state.task_sp + SAME_TASK_BYTES || sp + SAME_TASK_BYTES < state.task_sp)
        return;
    u32 now = uptime_ms();
    if (now - state.last_tick_ms >= TICK_MS) {
        state.last_tick_ms = now;
        state.ticks++;
        if (state.ticks <= TICKS_EARLY || ++state.countdown == TICKS_LATER) {
            state.countdown = 0;
            sample("tick");
        }
        state.write_due = 1;
    }
    if (!state.write_due || write_would_wake_disk_in_playback())
        return;
    state.write_due = 0;
    write_report();
    write_load_log();
}
