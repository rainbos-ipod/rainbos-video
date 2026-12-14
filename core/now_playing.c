/* The playing list's order caches, trimmed: the RainbOS 4G core's fix (ticket 0095) on RetailOS 1.3 (ticket 0242).
 * build.py's NOW_PLAYING_FIXES branch from the first instruction of three of Apple's list functions to the routines
 * here. The 3.1.1 findings are in rainbos-4g's docs/research/now-playing-list-memory.md (ticket 0056); 1.3's list
 * code is 3.1.1's with the list's fields moved (docs/research/video-core-address-map.md).
 *
 * A list caches, for each order o, its tracks in that order at +0x2fc[o], built by 0x1120bc, and (entry, position)
 * pairs sorted by entry at +0x3c0[o], for 0x9e57c; its entries, groups too, in another cache, from which 0x9a690
 * finds an entry by ID through +0x184, order 4. Playing builds the play order's tracks and pairs, and the entries of
 * orders 1 and 4: on a list of songs, three of the five are the same words.
 *
 * np_position replaces 0x9e57c, entry to position, with a scan of +0x2fc[o], so +0x3c0 is never built. np_find_id
 * replaces 0x9a690, ID to entry, with a scan of the play order's +0x2fc and then a walk of the list's tree, so the
 * entry caches are never built for a list without groups. Both first try the positions they answered last: Apple
 * asks about the playing song and the next one many times a second. np_build_order wraps 0x1120bc and, on a
 * shuffled list, frees +0x2fc[1] once the shuffle order is built; Apple rebuilds it from the tree if asked. */

typedef unsigned int u32;
typedef unsigned char u8;

#define W(p, o) (*(volatile u32 *)((u32)(p) + (o)))
#define B(p, o) (*(volatile u8 *)((u32)(p) + (o)))

extern void apple_list_resolve_order(u32 list, u32 *order, u8 *reverse);
extern int apple_list_build_order(u32 list, u32 order);
extern int apple_list_valid(u32 list);
extern void apple_list_free_cache(u32 array);
/* hooks.S: Apple's 0x1120bc from its second instruction on, after the push np_build_order's branch replaced. */
extern int np_build_order_stock(u32 list, u32 order);

/* The list's fields (3.1.1's in brackets): the track arrays (+0x264), the first order past the last (0x27), which
 * is the play order, the root entry (+0x24) and the flags whose bit 0 marks a shuffled list (+0xe4). An entry's
 * fields are 3.1.1's. */
#define TRACKS 0x2fc
#define PLAY_ORDER 0x31
#define ROOT 0x28
#define FLAGS 0xec

/* The track array of an order, built if missing: count at +0xc, entries from +0x10. */
static u32 tracks(u32 list, u32 *order, u8 *reverse)
{
    u32 arr;
    apple_list_resolve_order(list, order, reverse);
    if (*order == 0 || *order >= PLAY_ORDER)
        return 0;
    arr = W(list, TRACKS + 4 * *order);
    if (!arr) {
        apple_list_build_order(list, *order);
        arr = W(list, TRACKS + 4 * *order);
    }
    return arr;
}

/* A hint is trusted only after reading the array, which is current while its slot points at it: Apple frees a
 * list's caches whenever the list changes. So a stale hint costs a scan, never a wrong answer. */
#define HINTS 4
static u32 hint[HINTS], next_hint;

/* The index of entry in arr, or of the entry whose ID (+0x10) is id when entry is 0; -1 if none. */
static int find(u32 arr, u32 entry, u32 id)
{
    u32 n = W(arr, 0xc), i, k, e;
    for (k = 0; k < HINTS; k++) {
        u32 h = hint[k];
        for (i = h ? h - 1 : 0; i <= h + 1 && i < n; i++) {
            e = W(arr, 0x10 + 4 * i);
            if (entry ? e == entry : W(e, 0x10) == id)
                return (int)i;
        }
    }
    for (i = 0; i < n; i++) {
        e = W(arr, 0x10 + 4 * i);
        if (entry ? e == entry : W(e, 0x10) == id)
            break;
    }
    if (i == n)
        return -1;
    hint[next_hint] = i;
    next_hint = (next_hint + 1) % HINTS;
    return (int)i;
}

/* 0x9e57c(entry, order): the entry's position in the order, counted from the end when the order is reversed, or
 * -1. Apple's checks first: the entry, its list and its parent, and an order. */
int np_position(u32 entry, u32 order)
{
    u32 list, arr;
    u8 reverse = 0;
    int i;
    if (!entry || !(list = W(entry, 0)) || !W(entry, 4) || !order)
        return -1;
    if (!(arr = tracks(list, &order, &reverse)) || (i = find(arr, entry, 0)) < 0)
        return -1;
    return reverse ? (int)W(arr, 4) - 1 - i : i;
}

/* A walk of the list's tree for an ID the play order does not hold, such as a group's: a group (+0x1d bit 0) holds
 * its first child at +0x20; an entry links to the next at +8 and to its parent at +4. */
static u32 walk(u32 root, u32 id)
{
    u32 e = root;
    while (e) {
        if (W(e, 0x10) == id)
            return e;
        if ((B(e, 0x1d) & 1) && W(e, 0x20)) {
            e = W(e, 0x20);
            continue;
        }
        while (e && e != root && !W(e, 8))
            e = W(e, 4);
        e = (e && e != root) ? W(e, 8) : 0;
    }
    return 0;
}

/* 0x9a690(list, id): the entry with that ID, the root included, or 0. */
u32 np_find_id(u32 list, u32 id)
{
    u32 root, arr, order = PLAY_ORDER;
    u8 reverse;
    int i;
    if (!apple_list_valid(list) || !id || !(root = W(list, ROOT)))
        return 0;
    if (W(root, 0x10) == id)
        return root;
    if ((arr = tracks(list, &order, &reverse)) && (i = find(arr, 0, id)) >= 0)
        return W(arr, 0x10 + 4 * i);
    return walk(root, id);
}

/* 0x1120bc(list, order): builds +0x2fc[order]. On a shuffled list (+0xec bit 0), once another order is built, list
 * order +0x2fc[1] is only the source it was copied from. */
int np_build_order(u32 list, u32 order)
{
    int r = np_build_order_stock(list, order);
    if (r == 0 && order != 1 && list && (B(list, FLAGS) & 1) && W(list, TRACKS + 4 * order) && W(list, TRACKS + 4)) {
        apple_list_free_cache(W(list, TRACKS + 4));
        W(list, TRACKS + 4) = 0;
    }
    return r;
}
