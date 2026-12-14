/* API 1.5 (ticket 0244): replace_resource, as on the 4G's core. strings.c's hook at the exit of Apple's resource
 * chain lookup calls core_resource_extra after the extensions' strings and menus; this answers `data` where the
 * lookup answered `stock` for the type and ID an extension named. A menu strings.c has edited is not its stock any
 * more, so an extension cannot replace a menu another extension adds items to. */

#include "rainbos.h"

typedef unsigned int u32;

extern u32 apple_resource(u32 type, int id);
extern void core_log_line(const char *line);

#define MAX_RESOURCES 32

/* Published as the strings are: each entry is stored before the count that makes it visible to other tasks. */
static struct {
    u32 type, id, stock, data;
} resources[MAX_RESOURCES];
static u32 n_resources;

static char *hex_at(char *p, u32 v)
{
    int shift = 28;
    *p++ = '0';
    *p++ = 'x';
    while (shift > 0 && !(v >> shift))
        shift -= 4;
    for (; shift >= 0; shift -= 4)
        *p++ = "0123456789abcdef"[(v >> shift) & 15];
    return p;
}

static char *text_at(char *p, const char *t)
{
    while (*t)
        *p++ = *t++;
    return p;
}

/* The ID as the lookup takes it: the resource files keep IDs in 16 bits and callers sign-extend them. */
int core_replace_resource(u32 type, int id, const void *stock, const void *data)
{
    char line[96], *p = line;
    u32 n = n_resources, now = apple_resource(type, id);
    if (n < MAX_RESOURCES && now == (u32)stock && data) {
        resources[n].type = type;
        resources[n].id = (u32)id;
        resources[n].stock = (u32)stock;
        resources[n].data = (u32)data;
        __asm__ volatile("" ::: "memory");
        n_resources = n + 1;
        return 0;
    }
    p = text_at(p, "refuse resource ");
    p = hex_at(p, type);
    p = text_at(p, " ");
    p = hex_at(p, (u32)id);
    if (n == MAX_RESOURCES || !data) {
        p = text_at(p, n == MAX_RESOURCES ? ": the core's table is full" : ": no data");
    } else {
        p = text_at(p, ": the lookup answers ");
        p = hex_at(p, now);
        p = text_at(p, ", not ");
        p = hex_at(p, (u32)stock);
    }
    *p = 0;
    core_log_line(line);
    return -1;
}

void core_resource_extra(u32 type, int id, u32 *result)
{
    for (u32 n = 0, count = *(volatile u32 *)&n_resources; n < count; n++)
        if (resources[n].id == (u32)id && resources[n].type == type && resources[n].stock == *result)
            *result = resources[n].data;
}
