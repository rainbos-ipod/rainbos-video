/* The RainbOS Video symbol file: Apple's RetailOS 1.3 functions and the named hook sites, by address in the code
 * alias at 0, where osos runs. Names and addresses only, never Apple's bytes. It is a linker script, so the core and
 * extensions bind to it directly. One file serves the 5G (Firmware-13.6.3, the same file as Firmware-20.6.3) and the
 * 5.5G (Firmware-25.6.3): their osos hold the same bytes up to the end of Apple's code at 0x7358c4.
 *
 * Every address here is marked V in docs/research/video-core-address-map.md: checked against Apple's image. A name
 * with 3.1.1's meaning keeps 3.1.1's name; where 1.3's calls take other arguments, the comment says so. */

/* Files. 1.3's files are C++ objects. Paths are volume-relative C strings with backslashes and no leading
 * separator, as Apple's own ("iPod_Control\\Device\\..."); the data volume is volume 0. */
apple_open           = 0x120ee0; /* (volume, path, mode, block bytes) -> a file object, or a negative error; mode 1
                                    reads, 2 reads and writes, and bit 2 seeks to the end; Apple passes 0x400 */
apple_file_open      = 0x120ee0; /* the same call under the name rainbos.h's apple_open for extensions binds */
apple_read           = 0x120f9c; /* (file, buf, len) -> bytes read, or a negative error */
apple_write          = 0xbfe74;  /* (file, buf, len) -> bytes written, or a negative error */
apple_close          = 0xbfe20;  /* (file): the object's destructor, through its vtable + 4 */
apple_remove         = 0xcb8fc;  /* (path, volume) -> 0, or a negative error: deletes the file, through the volume's
                                    vtable + 0x5c; 0xa4770 calls it to delete a Play Counts file of the wrong size.
                                    Opening a file to write keeps its old bytes past what is written, so a file
                                    written whole is deleted first */

/* Folders: an iterator in 0x44 bytes the caller gives, not a handle. */
apple_dir_open       = 0x1e45d4; /* (iterator, path, recurse, volume) */
apple_dir_next       = 0x1e42d4; /* (iterator, &name, &flag) -> 1 and the next name in name, 0 at the end; name is a
                                    string object {apple_string_vtable, char pointer}, its text a heap copy */
apple_dir_end        = 0x1e4720; /* (iterator): the destructor; it does not free the iterator's bytes */
apple_string_free    = 0x2247bc; /* (&string): the string object's destructor, which frees its text */
apple_string_vtable  = 0x676ad4; /* the vtable a string object starts with, as 0xc9fa0 makes one for the names */

/* Search. 1.3 holds Apple's Search on every Video and hides it on the 5G by asking one gate. */
apple_search_shown   = 0x130b30; /* () -> 1 when Search shows, 0 when the hardware version (0x265164, from sysinfo)
                                    has generation 0xb and a board revision below 0x11, a 5G. Its callers: the
                                    Music menu's builder 0x130ca4 (the two Search rows, call at 0x130cd0), the main
                                    menu's item mask 0x105a04 (Search's bit 0x10000000, call at 0x105b2c), and
                                    0x1ea56c, a tail call named in the table word at 0x4fcef8 */
apple_search_5g_no   = 0x130b50; /* the gate's 5G answer, movlo r0, #0 (0x33a00000); the next word returns */

/* Resources. */
apple_resource       = 0x21f3dc; /* (type, id) -> the resource in the current context's chain, or 0 */

/* Memory. */
apple_alloc          = 0x11ca20; /* (bytes, 2) -> block or 0; the 2 is what Apple's own malloc, 0x25a974, passes */
apple_free           = 0x25a8f4; /* (block) */

/* EQ, for Custom EQ (ticket 0243). The library's preset list is at + 0xbec (3.1.1: + 0xbbc); a preset and its
 * node are laid out as on 3.1.1. */
apple_eq_preset_add  = 0xd83d0;  /* (library, preset) -> the node, placed in name order, or 0: preset is 0x218
                                    bytes, a counted UTF-16 name at + 2 and ten filter numbers times 100 at + 0x204 */
apple_eq_preset_find = 0xe07f4;  /* (library, name) -> the node with that name, or 0 */
apple_eq_preset_choose = 0xb274c; /* (library, name, 0) applies the named preset, as choosing it in Settings > EQ
                                    does: the values to the player [library + 4] through 0xace48, the name to
                                    player + 0x14 */
/* Apple's 55 filter records of 40 bytes, b0 b1 b2 a1 a2 in Q24 at 44.1 kHz and then at 48 kHz, record 0 empty. 1.3
 * holds two such tables, as 3.1.1 does: at start-up 0xcfe9c points the table word at 0x10823ff4, the same bytes as
 * 3.1.1's 0x10392e74, when 0x265460 answers 1, and else at this one, which a Video's generation 0xb makes it do (V in
 * rainbow-emu, where Apple's presets still change the sound); 3.1.1 holds the same bytes at 0x103925dc. 0xdbd84 gives
 * record n from the table word while n is below the count, else this table's empty record 0. */
apple_eq_filters     = 0x1082375c;
apple_eq_filter_count = 0x10823754;
apple_eq_filter_table = 0x10823758;

/* The script engine. 1.3's TCmd program has its functions at IDs 3961 to 5009 and its natives at 5010 to 5092. */
apple_new_function   = 0xcf288;  /* (0, C entry, nargs, flags, scope, tagged ID) -> a function object or 0 */
apple_store_ref      = 0x15ffd8; /* (slot, value): stores a VM value, releasing the old one and retaining the new */
apple_script_scope   = 0x108c880c; /* a word: the scope apple_find_global and apple_call take */
apple_find_global    = 0xfc140;  /* (scope, tagged ID, &slot) */
apple_call           = 0xd466c;  /* (scope, [function + 0x34], nargs, argv, &result) runs a script function */

/* Hook sites an extension may name. */
site_parse_start     = 0xb4a64; /* the database load's first instruction; r0 the music manager; push */
site_event           = 0x15173c; /* the event loop 0x151714 has received an event: r5 its handler table; cmp r5, #0 */
site_about_version_counted = 0x9eebc; /* About's version has been copied to a counted string at sp + 0x88, its
                                    length byte and then its characters, about to be converted for the screen; r4 the
                                    view; mov r1, r4 */
site_eq_presets_made = 0xa6da8; /* the library load's preset step, 0xa6d34, has made Apple's EQ presets (0xa6bd0)
                                    and the unnamed one (0xd83d0) and set + 0xbf2; r4 the library; mov r0, r5 */

/* The screen controller's and the list's natives, as Apple's script calls them (API 1.3, ticket 0244). 1.3's natives
 * are virtual members, called here directly with the C object of global 5010 (the controller) or 5011 (the list). */
apple_title          = 0x1d2974; /* (controller, element, string ID, provider): the next screen's title */
apple_title_save     = 0x1d29bc; /* (controller, element) */
apple_clear_key      = 0x1d2218; /* (controller, group, code): saves a key's handler on the screen showing */
apple_on_key         = 0x1d27f8; /* (controller, group, code, tagged handler ID) */
apple_on_enter       = 0x1d27e8; /* (controller, tagged handler ID): the next level's on-enter handler */
apple_on_return      = 0x1d2768; /* (controller, tagged handler ID): runs when the next screen is pushed over this */
apple_list_header    = 0x19e790; /* (list, view) */
apple_list_row       = 0x19ec7c; /* (list) -> the highlighted row, or -1 */
apple_view_find      = 0x222dd0; /* (view, kind) -> the view or child of that kind, or 0 */
apple_view_invalidate = 0x21ac04; /* (view): marks the view for redrawing */
site_hold_add        = 0xadbb8;  /* Apple's add to On-The-Go (browser, row); the core's Options hook holds it */

/* Play lists, for the core's Now Playing list fix (ticket 0242). 1.3's list code is 3.1.1's with the list's fields
 * moved: the track arrays at + 0x2fc, the play order 0x31, the root at + 0x28. */
apple_list_resolve_order = 0xeae38; /* (list, &order, &reverse): the play order to the order it stands for */
apple_list_build_order = 0x1120bc; /* (list, order) -> 0: builds the order's track array at + 0x2fc + 4 x order */
apple_list_valid     = 0xad56c;  /* (list) -> 1 if it is a play list */
apple_list_free_cache = 0x964ec; /* (array): frees an order cache */
site_shuffle_albums  = 0xb4124;  /* starting a shuffled play list, 0xb40c4, after it has read + 0x92 into r2 and the
                                    hidden + 0x93, the songs inside albums, into r3; mov r0, r4 before the shuffle */
