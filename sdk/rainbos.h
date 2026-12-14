/* The RainbOS Video extension interface, API 1.0. An extension includes this header, binds Apple's functions through
 * the symbol file apple.ld, and is packed by rainbos-tools' build_ext.py into a container the core loads at boot.
 *
 * The API keeps one version scale on every model (ticket 0181), and each model's core provides as much of it as it
 * has. The Video's core provides 1.0: the log, script functions and word patches. The entries API 1.1 and later add
 * on the 4G mono (strings, menu items, lists, counted memory, resources, audio stages, unmount and Options) come to
 * the Video as its core gains them, and the installer offers an extension only when the model's core provides the API
 * it needs. */

#ifndef RAINBOS_H
#define RAINBOS_H

#define RAINBOS_API_MAJOR 1
#define RAINBOS_API_MINOR 0

typedef unsigned int rainbos_u32;

/* A global ID as bytecode and menu action words name it. */
#define RAINBOS_TAG_ID(id) ((((rainbos_u32)(id)) << 2) | 2)

/* A function the script engine calls, as Apple calls its own C functions: the receiver, the argument count, the
 * arguments as VM values, and a slot for the result that holds nil. Integers are (n << 1) | 1, IDs (id << 2) | 2. */
typedef int (*rainbos_function)(rainbos_u32 receiver, rainbos_u32 nargs, rainbos_u32 *argv, rainbos_u32 *result);

/* The services the core gives an extension. Within a major version entries are only ever added at the end, in the
 * same order as on every model. */
struct rainbos_api {
    unsigned short major, minor;
    /* Adds a line to RainbOS\load.txt. */
    void (*log)(const char *line);
    /* Gives fn a global ID that bytecode and menu action words can name, as RAINBOS_TAG_ID(id). Returns the ID, or 0
     * when the core's table is full. On the Video the IDs start at 0x1400, above 1.3's last, 5092. */
    unsigned (*register_function)(rainbos_function fn);
    /* Replaces the word at an image offset if it holds expect. Returns 0, or -1 and logs if it does not. */
    int (*patch_word)(rainbos_u32 offset, rainbos_u32 expect, rainbos_u32 value);
};

/* The core calls this once, after loading the extension and before installing its hooks. */
void rainbos_init(const struct rainbos_api *api);

/* A hook handler runs before the instruction its site held. It gets the registers at the site, r[0] to r[12] and
 * lr at r[13]; what it writes there takes effect when it returns. The stack pointer at the site is RAINBOS_SP(r). */
typedef void (*rainbos_hook)(rainbos_u32 *r);
#define RAINBOS_SP(r) ((rainbos_u32)&(r)[14])

#endif
