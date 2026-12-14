/* API 1.1 and 1.2 on the Video: strings, value strings, menu items and Settings items (ticket 0243), the 4G core's
 * design on RetailOS 1.3. The core answers Apple's resource lookup at the exit of its chain walk 0x21f254
 * (hook_resource): 'Str ' for the IDs extensions registered, and 'Menu' with a copy of Apple's menu that holds the
 * items extensions added. Apple's 'Str ' data is zero-terminated UTF-8, as on 3.1.1, so a registered string is
 * answered with its text. 1.3's English resource file is in osos at 0x331d9c; the layouts below are read from it. */

#include "rainbos.h"

typedef unsigned int u32;

extern u32 apple_resource(u32 type, int id);
extern void core_log_line(const char *line);
extern void core_resource_extra(u32 type, int id, u32 *result);

#define TYPE_STR 0x53747220u  /* 'Str ' */
#define TYPE_MENU 0x4d656e75u /* 'Menu' */
/* Extension strings take IDs from here. 1.3's resources use -0x253 to 0x7803 and nothing from 0x7a00 to 0x7aff;
 * a menu item holds a label's ID in 16 bits. */
#define FIRST_STRING_ID 0x7a00
#define MAX_STRINGS 256
/* A Menu resource is a count and then items of ten words: a size word of 0x24, the kind, the item class's
 * function, the action, two words, a position code over the label's ID, a word whose low half is the value ID a
 * Settings item shows on its right (Apple's high half is 0x6000 for Settings), the label's ID again and a word.
 * 3.1.1 keeps the position code one word earlier and the value ID in a word of its own. Every menu numbers its
 * position codes from 0x308; the items after them carry none. */
#define ITEM_WORDS 10
#define ITEM_SIZE 0x24
#define ITEM_ACTION 3
#define ITEM_LABEL 6
#define ITEM_VALUE 7
#define ITEM_LABEL_AGAIN 8
/* At most 32: edit_menu marks the edits it has applied in one word. */
#define MAX_ITEM_EDITS 32
#define MAX_EDITED_MENUS 4
#define MAX_MENU_ITEMS 24
/* Settings, whose items show a value (V: Menu 0x6016 in 1.3's English file, 18 items from About to Reset All
 * Settings). */
#define SETTINGS_MENU 0x6016

/* The counts are initialised data, reloaded with the image at every start, so they read 0 however early a lookup
 * comes; the tables are .bss, which core.c zeroes at the first hook, before any extension loads. Each entry is in
 * place before the count that publishes it. Menu edits are used only once menus_ready is set after the loader, so
 * every edit is in before any menu is built. */
__attribute__((section(".data"))) static volatile u32 n_strings = 0;
__attribute__((section(".data"))) static volatile u32 menus_ready = 0;
__attribute__((section(".data"))) static u32 n_item_edits = 0;
__attribute__((section(".data"))) static u32 n_menu_ids = 0;
static const char *strings[MAX_STRINGS];
static rainbos_value values[MAX_STRINGS];
static struct {
    u32 menu, after, action, label, value;
} item_edits[MAX_ITEM_EDITS];
static u32 menu_ids[MAX_EDITED_MENUS];
static struct {
    u32 stock; /* Apple's menu the copy was built from, 0 until built */
    u32 words[1 + MAX_MENU_ITEMS * ITEM_WORDS];
} edited_menus[MAX_EDITED_MENUS];

static u32 irq_off(void)
{
    u32 cpsr, off;
    __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0xc0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(off)::"memory");
    return cpsr;
}

static void irq_restore(u32 cpsr) { __asm__ volatile("msr cpsr_c, %0" ::"r"(cpsr) : "memory"); }

static void copy_words(u32 *d, const u32 *s, u32 n)
{
    while (n--)
        *d++ = *s++;
}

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

static char *dec_at(char *p, u32 v)
{
    char digits[10];
    u32 n = 0;
    do
        digits[n++] = (char)('0' + v % 10);
    while (v /= 10);
    while (n)
        *p++ = digits[--n];
    return p;
}

static char *text_at(char *p, const char *t)
{
    while (*t)
        *p++ = *t++;
    return p;
}

unsigned core_register_string(const char *text)
{
    u32 n = n_strings;
    if (n == MAX_STRINGS || !text)
        return 0;
    strings[n] = text;
    values[n] = 0;
    __asm__ volatile("" ::: "memory");
    n_strings = n + 1;
    return FIRST_STRING_ID + n;
}

unsigned core_register_value(rainbos_value value)
{
    u32 n = n_strings;
    if (n == MAX_STRINGS || !value)
        return 0;
    strings[n] = 0;
    values[n] = value;
    __asm__ volatile("" ::: "memory");
    n_strings = n + 1;
    return FIRST_STRING_ID + n;
}

static int add_item(unsigned menu, u32 after, u32 action, unsigned label, unsigned value)
{
    u32 n = n_item_edits, slot = 0;
    while (slot < n_menu_ids && menu_ids[slot] != menu)
        slot++;
    if (n == MAX_ITEM_EDITS || slot == MAX_EDITED_MENUS) {
        char note[64];
        *text_at(hex_at(text_at(note, "refuse menu item for "), menu), ": the core's table is full") = 0;
        core_log_line(note);
        return -1;
    }
    if (slot == n_menu_ids) {
        menu_ids[slot] = menu;
        edited_menus[slot].stock = 0;
        n_menu_ids = slot + 1;
    }
    item_edits[n].menu = menu;
    item_edits[n].after = after;
    item_edits[n].action = action;
    item_edits[n].label = label & 0xffff;
    item_edits[n].value = value & 0xffff;
    n_item_edits = n + 1;
    return 0;
}

int core_add_menu_item(unsigned menu, u32 after, u32 action, unsigned label)
{
    return add_item(menu, after, action, label, 0);
}

int core_add_setting(unsigned after, u32 action, unsigned label, unsigned value)
{
    return value ? add_item(SETTINGS_MENU, after, action, label, value) : -1;
}

/* From core_boot once every extension has loaded. */
void core_extensions_loaded(void)
{
    menus_ready = 1;
}

/* Builds slot's menu from Apple's `stock` with every edit for it, each after the first item with its `after`
 * action, or for a Settings item its `after` value ID, and logs the outcome. A menu whose items are not the shape
 * the edits expect, or that would grow past MAX_MENU_ITEMS, is left as Apple's: its copy's count stays 0. An added
 * item copies the item it follows, kind and class included; it takes the next position code when that item has
 * one. */
static void edit_menu(u32 slot, const u32 *stock)
{
    u32 id = menu_ids[slot], count = stock[0], edits = 0, code = 0, added = 0, used = 0, fits = 1;
    u32 *out = edited_menus[slot].words, *at = out + 1;
    char note[112], *p;
    for (u32 e = 0; e < n_item_edits; e++)
        edits += item_edits[e].menu == id;
    if (count > MAX_MENU_ITEMS || count + edits > MAX_MENU_ITEMS)
        fits = 0;
    for (u32 i = 0; fits && i < count; i++) {
        const u32 *item = stock + 1 + i * ITEM_WORDS;
        if (item[0] != ITEM_SIZE)
            fits = 0;
        else if (item[ITEM_LABEL] >> 16 > code)
            code = item[ITEM_LABEL] >> 16;
    }
    for (u32 i = 0; fits && i < count; i++) {
        const u32 *item = stock + 1 + i * ITEM_WORDS;
        copy_words(at, item, ITEM_WORDS);
        at += ITEM_WORDS;
        for (u32 e = 0; e < n_item_edits; e++) {
            u32 key = item_edits[e].value ? item[ITEM_VALUE] & 0xffff : item[ITEM_ACTION];
            if (item_edits[e].menu != id || item_edits[e].after != key || (used >> e & 1))
                continue;
            used |= 1u << e;
            copy_words(at, item, ITEM_WORDS);
            at[ITEM_ACTION] = item_edits[e].action;
            at[ITEM_LABEL] = (item[ITEM_LABEL] >> 16 ? ++code << 16 : 0) | item_edits[e].label;
            at[ITEM_LABEL_AGAIN] = item_edits[e].label;
            if (item_edits[e].value)
                at[ITEM_VALUE] = (item[ITEM_VALUE] & 0xffff0000u) | item_edits[e].value;
            at += ITEM_WORDS;
            added++;
        }
    }
    out[0] = fits ? count + added : 0;
    edited_menus[slot].stock = (u32)stock;

    p = hex_at(text_at(note, "menu "), id);
    if (!fits) {
        p = text_at(p, ": left as Apple's; its ");
        p = dec_at(p, count);
        p = text_at(p, " items and ");
        p = dec_at(p, edits);
        p = text_at(p, " added are not a menu the core can edit");
    } else {
        p = text_at(p, ": ");
        p = dec_at(p, added);
        p = text_at(p, " of ");
        p = dec_at(p, edits);
        p = text_at(p, edits == 1 ? " item added, " : " items added, ");
        p = dec_at(p, count + added);
        p = text_at(p, added == edits ? " items" : " items; the rest name an item the menu lacks");
    }
    *p = 0;
    core_log_line(note);
}

/* The text of a value string: the string its function names, Apple's or a registered one, looked up again so
 * that Apple's are in the chosen language. A value naming another value string gets no text, so lookups can't
 * nest further. */
static u32 value_text(u32 n)
{
    u32 id = values[n]() & 0xffff, m = id - FIRST_STRING_ID;
    if (m < n_strings)
        return values[m] ? 0 : (u32)strings[m];
    return id ? apple_resource(TYPE_STR, (short)id) : 0;
}

/* Called from hook_resource at the exit of Apple's chain lookup 0x21f254, before it returns *result: 0 if nothing
 * in the chain answered. Answers the strings extensions registered and swaps in edited menus, then lets
 * core_resource_extra (API 1.5) have its say. Apple looks resources up from several tasks; a menu is built with
 * interrupts off, so two tasks can't build one slot at once. */
void core_resource(u32 type, u32 id, u32 *result)
{
    if (type == TYPE_STR) {
        u32 n = id - FIRST_STRING_ID;
        if (!*result && n < n_strings)
            *result = values[n] ? value_text(n) : (u32)strings[n];
    } else if (type == TYPE_MENU && *result && menus_ready) {
        for (u32 slot = 0; slot < n_menu_ids; slot++) {
            if (menu_ids[slot] != id)
                continue;
            u32 flags = irq_off();
            if (!edited_menus[slot].stock)
                edit_menu(slot, (const u32 *)*result);
            irq_restore(flags);
            if (edited_menus[slot].stock == *result && edited_menus[slot].words[0])
                *result = (u32)edited_menus[slot].words;
            break;
        }
    }
    core_resource_extra(type, (int)id, result);
}
