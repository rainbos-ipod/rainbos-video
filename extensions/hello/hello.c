/* The first RainbOS extension, on the Video: the About screen shows "Hello" as its version, and the load log says so.
 * It also registers a script function, so the log shows the ID the core gave it. */

#include "rainbos.h"

static const char VERSION[] = "Hello";
static const struct rainbos_api *rb;
static int logged;

static int hello(rainbos_u32 receiver, rainbos_u32 nargs, rainbos_u32 *argv, rainbos_u32 *result)
{
    (void)receiver, (void)nargs, (void)argv, (void)result;
    rb->log("hello: hello called");
    return 1;
}

static char *hex(char *p, unsigned v)
{
    *p++ = '0';
    *p++ = 'x';
    for (int s = 12; s >= 0; s -= 4)
        *p++ = "0123456789abcdef"[(v >> s) & 15];
    *p = 0;
    return p;
}

void rainbos_init(const struct rainbos_api *api)
{
    static char line[48] = "hello: registered function ";
    rb = api;
    unsigned id = api->register_function(hello);
    char *p = line;
    while (*p)
        p++;
    hex(p, id);
    api->log(id ? line : "hello: the core's function table is full");
}

/* At site_about_version_counted the version, which the core has made "RainbOS 0.1", is a counted string at
 * sp + 0x88: its length, then its characters. The next instructions convert it for the screen. */
void on_about_version(rainbos_u32 *r)
{
    unsigned char *text = (unsigned char *)(RAINBOS_SP(r) + 0x88);
    text[0] = sizeof VERSION - 1;
    for (unsigned i = 0; i < sizeof VERSION - 1; i++)
        text[1 + i] = VERSION[i];
    if (!logged) {
        logged = 1;
        rb->log("hello: the About screen's version reads Hello");
    }
}
