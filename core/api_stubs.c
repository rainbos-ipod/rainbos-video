/* The API entries the Video's core does not provide yet (sdk/rainbos.h). Each is weak: the file that implements an
 * entry defines the same name and the linker takes that one. A stub logs and answers as a full table does, so an
 * extension built for an older minor that calls it anyway sees a refusal, not a crash. */

#include "rainbos.h"

typedef unsigned int u32;

extern void core_log_line(const char *line);

#define WEAK __attribute__((weak))

static void missing(const char *what)
{
    core_log_line(what);
}

WEAK unsigned core_register_string(const char *text)
{
    (void)text;
    missing("refuse register_string: not in this core");
    return 0;
}

WEAK int core_add_menu_item(unsigned menu, u32 after, u32 action, unsigned label)
{
    (void)menu, (void)after, (void)action, (void)label;
    missing("refuse add_menu_item: not in this core");
    return -1;
}

WEAK unsigned core_register_value(rainbos_value value)
{
    (void)value;
    missing("refuse register_value: not in this core");
    return 0;
}

WEAK int core_add_setting(unsigned after, u32 action, unsigned label, unsigned value)
{
    (void)after, (void)action, (void)label, (void)value;
    missing("refuse add_setting: not in this core");
    return -1;
}

WEAK int core_open_list(const struct rainbos_list *list)
{
    (void)list;
    missing("refuse open_list: not in this core");
    return -1;
}

WEAK void core_redraw_row(unsigned row)
{
    (void)row;
}

WEAK void core_close_list(void)
{
}

WEAK void *core_alloc(u32 bytes)
{
    (void)bytes;
    missing("refuse alloc: not in this core");
    return 0;
}

WEAK void core_free(void *block)
{
    (void)block;
}

WEAK int core_replace_resource(u32 type, int id, const void *stock, const void *data)
{
    (void)type, (void)id, (void)stock, (void)data;
    missing("refuse replace_resource: not in this core");
    return -1;
}

WEAK int core_add_audio(unsigned order, rainbos_audio stage)
{
    (void)order, (void)stage;
    missing("refuse add_audio: not in this core");
    return -1;
}

WEAK int core_on_unmount(void (*fn)(void))
{
    (void)fn;
    missing("refuse on_unmount: not in this core");
    return -1;
}

WEAK int core_add_option(unsigned order, const struct rainbos_option *option)
{
    (void)order, (void)option;
    missing("refuse add_option: not in this core");
    return -1;
}

/* The resource lookup's extra answers: replaced resources (API 1.5). Called by core_resource (strings.c) after the
 * core's own strings and menus; it may change *result. */
WEAK void core_resource_extra(u32 type, int id, u32 *result)
{
    (void)type, (void)id, (void)result;
}

WEAK u32 core_own_function(u32 id)
{
    (void)id;
    return 0;
}
