#include "rainbos.h"
static const struct rainbos_api *rb;
static char marks[8];
static char buf[32];
static const char *names[] = {"First", "Second", "Third", "Fourth", "Fifth", "Sixth"};
static const char *row_a(unsigned row)
{
    unsigned i = 0;
    for (const char *p = names[row]; *p; p++) buf[i++] = *p;
    if (marks[row]) { buf[i++] = ' '; buf[i++] = '*'; }
    buf[i] = 0;
    return buf;
}
static const char *row_b(unsigned row) { return row == 0 ? "Inner one" : "Inner two"; }
static void closed_b(void) { rb->log("listtest: inner closed"); }
static void choose_b(unsigned row) { rb->log(row ? "listtest: inner chose 1" : "listtest: inner chose 0"); rb->close_list(); }
static struct rainbos_list inner = {0, 2, row_b, choose_b, closed_b};
static void choose_a(unsigned row)
{
    if (row == 1) { rb->log(rb->open_list(&inner) ? "listtest: inner refused" : "listtest: inner opened"); return; }
    marks[row] = !marks[row];
    rb->log("listtest: marked");
    rb->redraw_row(row);
}
static void closed_a(void) { rb->log("listtest: outer closed"); }
static struct rainbos_list outer = {0, 6, row_a, choose_a, closed_a};
static int open_fn(rainbos_u32 r, rainbos_u32 n, rainbos_u32 *a, rainbos_u32 *res)
{
    (void)r, (void)n, (void)a, (void)res;
    rb->log(rb->open_list(&outer) ? "listtest: open refused" : "listtest: opened");
    return 1;
}
static const char *opt_text(rainbos_u32 m, int row) { (void)m; return row >= -1 ? "Test Option" : 0; }
static int opt_choose(rainbos_u32 m, int row) { (void)m, (void)row; rb->log("listtest: option chosen"); return rb->open_list(&inner); }
static const struct rainbos_option opt = {opt_text, opt_choose};
extern unsigned apple_resource(unsigned type, int id);
static void unmounting(void) { rb->log("listtest: unmount"); }
void rainbos_init(const struct rainbos_api *api)
{
    rb = api;
    unsigned fn = api->register_function(open_fn);
    unsigned label = api->register_string("List Test");
    outer.title = label;
    inner.title = api->register_string("Inner");
    if (api->add_menu_item(0x5f78, RAINBOS_TAG_ID(4152), RAINBOS_TAG_ID(fn), label)) api->log("listtest: no menu item");
    if (api->add_option(10, &opt)) api->log("listtest: no option");
    if (api->on_unmount(unmounting)) api->log("listtest: no unmount");
    if (api->replace_resource(0x53747220, 0x5f7e, (const void *)apple_resource(0x53747220, 0x5f7e), "Musik"))
        api->log("listtest: no resource");
    api->log("listtest: ready");
}
