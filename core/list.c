/* API 1.3 and 1.8 on the Video (ticket 0244): extension lists on Apple's browse list screens, and Options, the list
 * holding Select on a row of a music list opens. The 4G core's list.c, ported to 1.3; what it relies on is in
 * docs/research/video-lists.md.
 *
 * The browse object answers the screens' rows through its vtable word 0x670fc8 (+0x74), which holds a pointer, not
 * an offset as on 3.1.1. The core points that word at list_rows at boot, which answers from the open lists and
 * passes everything else to Apple's method. Opening a list picks a screen that is not showing, sets the next screen's
 * title and the browse object's row count for that screen, and binds Select and Menu to the core's own functions,
 * which call the extension. Apple keeps a record of each level it enters and runs the level's on-enter handler again
 * when Menu comes back to it; the core's handler then shows that level's list again, with its count and highlight. */

#include "rainbos.h"

typedef unsigned int u32;

extern int apple_find_global(u32 scope, u32 tagged_id, u32 *slot);
extern int apple_call(u32 scope, u32 function, u32 nargs, u32 *argv, u32 *result);
extern void apple_store_ref(u32 *slot, u32 value);
extern u32 *apple_new_function(u32 parent, rainbos_function entry, u32 nargs, u32 flags, u32 scope, u32 tagged_id);
extern void apple_title_save(u32 controller, u32 element);
extern void apple_title(u32 controller, u32 element, u32 string_id, u32 provider);
extern void apple_on_enter(u32 controller, u32 handler);
extern void apple_on_key(u32 controller, u32 group, u32 code, u32 handler);
extern void apple_on_return(u32 controller, u32 handler);
extern void apple_clear_key(u32 controller, u32 group, u32 code);
extern void apple_list_header(u32 list, u32 view);
extern u32 apple_list_row(u32 list);
extern u32 apple_view_find(u32 view, u32 kind);
extern void apple_view_invalidate(u32 view);
extern void core_sync_code(void);
extern unsigned core_register_string(const char *text);

#define NIL 0x80000001u
#define SCOPE (*(volatile u32 *)0x108c880c)
#define NATIVE_OBJECT 0x2c
#define FUNCTION_CODE 0x34
#define TAG_INT(n) ((((u32)(n)) << 1) | 1)
#define RAM_WINDOW 0x10000000u

/* The core's own script functions take IDs after the extensions' 64, from 0x1400. */
#define LIST_FIRST_ID 0x1440
#define LIST_FUNCTIONS 4
#define LIST_ENTER_ID (LIST_FIRST_ID + 0)
#define LIST_CHOOSE_ID (LIST_FIRST_ID + 1)
#define LIST_BACK_ID (LIST_FIRST_ID + 2)
#define LIST_RELEASE_ID (LIST_FIRST_ID + 3)
#define LIST_DEPTH 8

/* Apple's script globals and functions, as Artists (function 4200) uses them: the screen controller, the list, the
 * browse object that answers the list screens' rows, the default keys, the push and the back handler. */
#define G_CONTROLLER 5010
#define G_LIST 5011
#define G_BROWSE 5028
#define F_DEFAULT_KEYS 4073
#define F_PUSH 3981
#define F_BACK 3973
#define TITLE_ELEMENT 0x5fbc
#define TITLE_PROVIDER 0x80
#define HEADER_VIEW 0x5fba
#define GROUP_3 3
/* Select's bit in the buttons the click wheel driver holds, as on 3.1.1. */
#define BUTTONS (*(volatile u32 *)0x1081d9b8)
#define BUTTON_SELECT 0x01
#define KEY_MENU 0x6e
#define KEY_CLICK 0x6f
#define KEY_3_10 0x10
/* The list's list view, and the highlight it keeps at + 0xa8: its vtable + 0x12c sets the row, clamped to the
 * list's rows, as stock does when the wheel moves it. */
#define LIST_VIEW 0x28
#define LIST_VIEW_KIND 0x1700
#define VIEW_HIGHLIGHT 0xa8
#define HIGHLIGHT_SET 0x12c

/* The browse object: its vtable, the row text method's word, and its method that tells a list a value changed.
 * 1.3's vtable words hold pointers. */
#define BROWSE_ROWS_WORD 0x670fc8u
#define BROWSE_ROWS_STOCK 0x1ec614u
#define BROWSE_CHANGED 0x54
#define TYPE_STR 0x53747220u  /* 'Str ' */
#define TYPE_VMAX 0x564d6178u /* 'VMax' */

/* The screen controller's navigation object at + 0xe0 keeps the current level at + 4, a record Apple makes when a
 * screen is entered: + 0x10 is the level under it, + 0x24 its on-enter handler, which Apple runs again when Menu
 * comes back to the level. */
#define CONTROLLER_NAV 0xe0
#define NAV_LEVEL 4
#define LEVEL_UNDER 0x10
#define LEVEL_ON_ENTER 0x24
#define LEVEL_WALK 32
/* The list's current screen, whose ID is the low half of + 0x1c. */
#define LIST_SCREEN 0x24
#define VIEW_ID 0x1c

/* Apple's list screens that the browse object answers, each with its count's value ID and field in the browse
 * object, its rows' string ID, and the on-enter handler of Apple's own level on it. Pushing a screen that is already
 * showing leaves the wheel dead on 3.1.1, so a list opened from a list goes on another screen; and a screen Apple's
 * own level under it uses keeps Apple's rows. */
static const struct screen {
    unsigned short view, count_id, count, rows, apple_enter;
} screens[] = {
    {0x5fa6, 0x6385, 0xcc, 0x6423, 4202}, /* Artists */
    {0x5fa4, 0x6382, 0xc4, 0x6421, 4184}, /* Albums */
    {0x5fa8, 0x6386, 0xd0, 0x6424, 4208}, /* Genres */
    {0x5fa1, 0x6387, 0xd4, 0x6425, 4141}, /* Playlists */
};
#define SCREENS (sizeof screens / sizeof screens[0])
#define NO_SCREEN SCREENS

typedef int (*rows_method)(u32 self, u32 type, u32 id, u32 index, u32 *out);

static struct level {
    const struct rainbos_list *list;
    u32 record, screen, row;
} levels[LIST_DEPTH];
static u32 depth;
static u32 installed;
static u32 controller_object;
/* The browse object, once a list has opened; drop reads it without asking the script engine, since the event
 * hook calls drop. */
static u32 browse_object;
static u32 saved_count[SCREENS];

static u32 word(u32 address) { return *(volatile u32 *)address; }

static u32 global(u32 id)
{
    u32 slot = NIL;
    apple_find_global(SCOPE, RAINBOS_TAG_ID(id), &slot);
    return slot;
}

/* The C object of a native global. The lookup adds a reference, which this releases; the global keeps the object. */
static u32 native(u32 id)
{
    u32 slot = global(id), object;
    if (slot == NIL)
        return 0;
    object = word(slot + NATIVE_OBJECT) & ~1u;
    apple_store_ref(&slot, NIL);
    return object;
}

static void call(u32 id, u32 nargs, u32 *argv)
{
    u32 slot = global(id), result = NIL;
    if (slot == NIL)
        return;
    apple_call(SCOPE, word(slot + FUNCTION_CODE), nargs, argv, &result);
    apple_store_ref(&result, NIL);
    apple_store_ref(&slot, NIL);
}

static u32 current_level(void)
{
    u32 nav = controller_object ? word(controller_object + CONTROLLER_NAV) : 0;
    return nav ? word(nav + NAV_LEVEL) : 0;
}

static int live(const struct level *v)
{
    u32 r = current_level(), n;
    if (!v->record)
        return 1;
    for (n = 0; r && n < LEVEL_WALK; n++, r = word(r + LEVEL_UNDER))
        if (r == v->record)
            return 1;
    return 0;
}

static u32 showing(void)
{
    u32 list = native(G_LIST), view = list ? word(list + LIST_SCREEN) : 0, i;
    for (i = 0; view && i < SCREENS; i++)
        if ((word(view + VIEW_ID) & 0xffff) == screens[i].view)
            return i;
    return NO_SCREEN;
}

/* The browse object's row text method, in place of Apple's: on each screen, the rows of the latest list on it. The
 * answer is a pointer to zero-terminated UTF-8, as Apple's own method gives. */
static int list_rows(u32 self, u32 type, u32 id, u32 index, u32 *out)
{
    if (type == TYPE_STR)
        for (u32 d = depth; d--;)
            if (screens[levels[d].screen].rows == id && live(&levels[d])) {
                const struct rainbos_list *l = levels[d].list;
                const char *text = index < l->rows ? l->row_text(index) : 0;
                *out = (u32)(text ? text : "");
                return 1;
            }
    return ((rows_method)BROWSE_ROWS_STOCK)(self, type, id, index, out);
}

/* Points the browse object's row word at list_rows, the first time a list opens. */
void list_install(void)
{
    volatile u32 *w = (volatile u32 *)(BROWSE_ROWS_WORD | RAM_WINDOW);
    if (installed || *w != BROWSE_ROWS_STOCK)
        return;
    *w = (u32)list_rows;
    core_sync_code();
    installed = 1;
}

static void count_changed(u32 browse, u32 id)
{
    ((void (*)(u32, u32, u32))word(word(browse) + BROWSE_CHANGED))(browse, TYPE_VMAX, id);
}

static void show_count(u32 browse, const struct level *v)
{
    const struct screen *s = &screens[v->screen];
    *(volatile u32 *)(browse + s->count) = v->list->rows;
    count_changed(browse, s->count_id);
}

static void drop(void)
{
    struct level *v = &levels[--depth];
    const struct rainbos_list *l = v->list;
    u32 browse = browse_object, d;
    for (d = 0; d < depth && levels[d].screen != v->screen; d++)
        ;
    if (d == depth && browse)
        *(volatile u32 *)(browse + screens[v->screen].count) = saved_count[v->screen];
    if (l->closed)
        l->closed();
}

void list_left(void)
{
    while (depth)
        drop();
}


static int in_use(u32 i, u32 shown)
{
    u32 r = current_level(), n;
    if (i == shown)
        return 1;
    for (n = 0; r && n < LEVEL_WALK; n++, r = word(r + LEVEL_UNDER))
        if (word(r + LEVEL_ON_ENTER) == RAINBOS_TAG_ID(screens[i].apple_enter))
            return 1;
    return 0;
}

static u32 free_screen(void)
{
    u32 shown = showing(), i;
    for (i = 0; i < SCREENS; i++)
        if (!in_use(i, shown))
            return i;
    return shown == 0 ? 1 : 0;
}

/* 1.3 has no function with 3.1.1's apple_list_select: the highlight's setter, then the list view redrawn. */
static void select_row(u32 list, u32 row)
{
    u32 view = apple_view_find(word(list + LIST_VIEW), LIST_VIEW_KIND), highlight;
    if (!view || !(highlight = word(view + VIEW_HIGHLIGHT)))
        return;
    ((void (*)(u32, u32))word(word(highlight) + HIGHLIGHT_SET))(highlight, row);
    apple_view_invalidate(view);
}

static int enter_list(u32 receiver, u32 nargs, u32 *argv, u32 *result)
{
    u32 controller = native(G_CONTROLLER), list = native(G_LIST), browse = native(G_BROWSE), record, d, back = 0;
    u32 screen;
    (void)receiver, (void)nargs, (void)argv, (void)result;
    if (!controller || !list || !browse || !depth)
        return 1;
    controller_object = controller;
    record = current_level();
    for (d = 0; d < depth; d++)
        if (levels[d].record == record) {
            while (depth > d + 1)
                drop();
            show_count(browse, &levels[d]);
            back = 1;
        }
    if (!back)
        levels[depth - 1].record = record;
    screen = TAG_INT(screens[levels[depth - 1].screen].view);
    apple_list_header(list, HEADER_VIEW);
    call(F_PUSH, 1, &screen);
    if (back)
        select_row(list, levels[depth - 1].row);
    apple_on_key(controller, GROUP_3, KEY_MENU, RAINBOS_TAG_ID(LIST_BACK_ID));
    apple_on_key(controller, GROUP_3, KEY_CLICK,
                 RAINBOS_TAG_ID(!back && BUTTONS & BUTTON_SELECT ? LIST_RELEASE_ID : LIST_CHOOSE_ID));
    return 1;
}

static int release(u32 receiver, u32 nargs, u32 *argv, u32 *result)
{
    u32 controller = native(G_CONTROLLER);
    (void)receiver, (void)nargs, (void)argv, (void)result;
    if (controller)
        apple_on_key(controller, GROUP_3, KEY_CLICK, RAINBOS_TAG_ID(LIST_CHOOSE_ID));
    return 1;
}

static int choose_row(u32 receiver, u32 nargs, u32 *argv, u32 *result)
{
    const struct rainbos_list *l = depth ? levels[depth - 1].list : 0;
    u32 list = native(G_LIST), row;
    (void)receiver, (void)nargs, (void)argv, (void)result;
    if (!l || !list || (row = apple_list_row(list)) >= l->rows)
        return 1;
    if (l->choose)
        l->choose(row);
    return 1;
}

static void back(u32 nargs, u32 *argv)
{
    drop();
    call(F_BACK, nargs, argv);
    if (depth && levels[depth - 1].record != current_level())
        list_left();
}

static int leave_list(u32 receiver, u32 nargs, u32 *argv, u32 *result)
{
    (void)receiver, (void)result;
    if (depth)
        back(nargs, argv);
    else
        call(F_BACK, nargs, argv);
    return 1;
}

static const rainbos_function list_functions[LIST_FUNCTIONS] = {enter_list, choose_row, leave_list, release};

/* hook_lookup's answer for the core's own IDs (core.c). */
u32 core_own_function(u32 id)
{
    u32 n = id - LIST_FIRST_ID;
    if (n >= LIST_FUNCTIONS)
        return 0;
    return (u32)apple_new_function(0, list_functions[n], 0, 0, SCOPE, RAINBOS_TAG_ID(id));
}

int core_open_list(const struct rainbos_list *l)
{
    u32 controller = native(G_CONTROLLER), browse = native(G_BROWSE), list = native(G_LIST), d;
    struct level *v;
    list_install();
    if (!installed || !l || !controller || !browse || !list)
        return -1;
    controller_object = controller;
    browse_object = browse;
    if (depth && !levels[depth - 1].record)
        drop();
    if (depth && levels[depth - 1].record != current_level())
        list_left();
    if (depth == LIST_DEPTH)
        return -1;
    if (depth)
        levels[depth - 1].row = apple_list_row(list);
    v = &levels[depth];
    v->list = l;
    v->record = 0;
    v->screen = free_screen();
    for (d = 0; d < depth && levels[d].screen != v->screen; d++)
        ;
    if (d == depth)
        saved_count[v->screen] = word(browse + screens[v->screen].count);
    depth++;
    apple_title_save(controller, TITLE_ELEMENT);
    apple_title(controller, TITLE_ELEMENT, l->title, TITLE_PROVIDER);
    apple_clear_key(controller, GROUP_3, KEY_3_10);
    apple_clear_key(controller, GROUP_3, KEY_MENU);
    apple_clear_key(controller, GROUP_3, KEY_CLICK);
    show_count(browse, v);
    apple_on_enter(controller, RAINBOS_TAG_ID(LIST_ENTER_ID));
    apple_on_return(controller, RAINBOS_TAG_ID(F_DEFAULT_KEYS));
    return 0;
}

void core_redraw_row(unsigned row)
{
    u32 list = native(G_LIST);
    if (depth && list)
        select_row(list, row);
}

void core_close_list(void)
{
    if (depth)
        back(0, 0);
}

/* Options, API 1.8: holding Select on a row of a music list runs Apple's add to On-The-Go, 0xadbb8, with the
 * browser and the row; the core's hook there (options.S) opens Options with the extensions' options that apply to
 * the row and returns as stock does when On-The-Go is not valid, so the row does not flash. With no option that
 * applies, Apple's add runs as stock. */
#define MAX_OPTIONS 8

static struct {
    unsigned order;
    const struct rainbos_option *option;
} options[MAX_OPTIONS];
static u32 n_options;
static const struct rainbos_option *shown[MAX_OPTIONS];
static u32 failed;
static u32 held_manager;
static int held_row;
static u32 passing;

static const char *option_text(unsigned row)
{
    const char *text;
    if (row == failed)
        return "Unavailable";
    text = shown[row]->text(held_manager, held_row);
    return text ? text : "";
}

static void option_choose(unsigned row)
{
    int result;
    passing = 1;
    result = shown[row]->choose ? shown[row]->choose(held_manager, held_row) : 0;
    passing = 0;
    if (result) {
        failed = row;
        core_redraw_row(row);
    }
}

static struct rainbos_list options_list = {0, 0, option_text, option_choose, 0};

/* Options' title is registered with the first option, so that a boot with none registers nothing. */
int core_add_option(unsigned order, const struct rainbos_option *option)
{
    u32 i;
    if (!options_list.title && option && !(options_list.title = core_register_string("Options")))
        return -1;
    if (!option || n_options == MAX_OPTIONS)
        return -1;
    for (i = n_options; i && options[i - 1].order > order; i--)
        options[i] = options[i - 1];
    options[i].order = order;
    options[i].option = option;
    n_options++;
    return 0;
}

/* r points at the saved r0 and r1: the browser and the row. Returns nonzero when Options opened, and Apple's add
 * must not run. */
int core_hold(u32 *r)
{
    u32 n = 0, i;
    list_install();
    if (passing || !installed || !n_options || !options_list.title)
        return 0;
    for (i = 0; i < n_options; i++)
        if (options[i].option->text && options[i].option->text(r[0], (int)r[1]))
            shown[n++] = options[i].option;
    if (!n)
        return 0;
    held_manager = r[0];
    held_row = (int)r[1];
    failed = MAX_OPTIONS;
    options_list.rows = n;
    return !core_open_list(&options_list);
}
