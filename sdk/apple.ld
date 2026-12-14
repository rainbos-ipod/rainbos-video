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

/* Script IDs, for extensions that open Apple's screens (ticket 0260; docs/research/video-lists.md), named as
 * rainbos-4g's apple.ld names 3.1.1's. Each comment gives the ID in decimal, as the research notes do, and 3.1.1's. */
apple_global_controller = 0x1392; /* 5010; 0x99d, the screen controller */
apple_global_list    = 0x1393;   /* 5011; 0x99e, the list */
apple_global_browse  = 0x13a4;   /* 5028; 0x9ad, the browse object; its + 0x1c is the browser, Options' first
                                    argument */
apple_function_back  = 0xf85;    /* 3973; 0x744, Menu's back */
apple_function_default_keys = 0xfe9; /* 4073; 0x79e, restores Play/Pause's default keys */
apple_function_artists = 0x1068; /* 4200; 0x83a, Music > Artists, the item's action */
apple_function_artists_enter = 0x106a; /* 4202; 0x83c, Artists' on-enter handler: binds its keys and the header,
                                    and pushes 0x5fa6 */
apple_menu_music     = 0x5f78;   /* 0x25ee, Menu: Music */
apple_view_title     = 0x5fbc;   /* 0x261f, the title element a list screen's title goes in */
apple_view_artists   = 0x5fa6;   /* 0x2610 */
apple_view_albums    = 0x5fa4;   /* 0x260f */
apple_view_genres    = 0x5fa8;   /* 0x2612 */
apple_view_playlists = 0x5fa1;   /* 0x260d */
/* Natives of the browse object, global 5028, which Artists (4200 and the 4201 it calls) runs. */
apple_browse_reset   = 0x1e7b98; /* (browse): clears the browser's choices, 0xb29b0(browser, 0) and
                                    0xb2894(browser, 1, 3); member 0x108 */
apple_artists_count  = 0x1e97bc; /* (browse): sets the Artists screen's row count, the table's count and All, at
                                    browse + 0xcc and tells the list (3.1.1 0xe0498); member 0x125 */

/* The music library (ticket 0260), 3.1.1's code with the fields moved. The browser, the browse object's + 0x1c,
 * stands where 3.1.1's music manager does; a sub-browser's main browser (apple_browse_main) holds the database at
 * + 0xcf8 (3.1.1: the manager's + 0xa70). A database's string pools are 3.1.1's moved by 4: titles at + 0xb4,
 * artists at + 0xe0. A track record holds its database at + 0 and the pool indices of its title at + 0x28 and its
 * artist at + 0x2c (3.1.1: + 0x24, + 0x28). */
apple_browse_main    = 0x9bc6c;  /* (browser) -> its main browser, itself when its byte + 0 is 1 */
apple_browse_list    = 0x9bb98;  /* (browser) -> the list the browse screens are showing (3.1.1 0x6bdac) */
apple_browse_node    = 0x9c8e4;  /* (list, order, 0, i) -> the list's i-th entry in sort order (3.1.1 0x6e4ac) */
apple_browse_nth     = 0x9c838;  /* (list, order, filter, i) -> the i-th entry in that order (3.1.1 0x6e400) */
apple_browse_keep    = 0x1142a8; /* (browser, entry, 0) -> nonzero if the entry passes the browse selection; it
                                    keeps the answer in the entry's byte + 0x1c (3.1.1 0x4e028, two arguments) */
apple_read_string_element = 0x10db84; /* (reader, 1, kind, pool, &slot, 1): reads an mhod string into the pool
                                    and its index into slot, as the importer reads kind 4 (3.1.1 0xb8880 takes no
                                    sixth argument) */
apple_pool_text      = 0x9f0c4;  /* (pool, index, buf): buf[0] the length, then up to 255 units (3.1.1 0x76c90) */
apple_hold_pools     = 0xa7200;  /* (database), before reading pools (3.1.1 0x98b48) */
apple_release_pools  = 0xb9f20;  /* (database), after (3.1.1 0xdfa74) */
apple_record_artist  = 0x9f904;  /* (record, &text, &units): the record's artist from the artists' pool, reading
                                    only the database at [record] and the index at [record + 0x2c] (3.1.1 0x78604) */

/* Album Artists' sites (ticket 0260). 1.3 keeps the Artists table in the browser: pool indices at + 0xc48, its
 * letters at + 0xc4c and its count at + 0xc50 (3.1.1: the manager's + 0xa8c and + 0xa90). */
site_import_skip     = 0xd81ec; /* the track parser 0xd7888 is about to skip an mhod it does not read, kinds 22,
                                   23 and 27 to 31 (its jump table at 0xd7e48): the header's length at [sp + 0x410],
                                   the mhod's at [sp + 0x414], its kind at [sp + 0x418]; r4 the track record, r6 the
                                   database, sb the reader; ldr r0, [sp, #0x414] (3.1.1 0xb6ec4) */
site_artist_row_name = 0x9cae8; /* 0x9cabc(browser, row, buf), the Artists table's row to its name, has its main
                                   browser in r0 and the browser in r4; ldr r1, [r4, #0xc50] (3.1.1 0x6e60c) */
site_artist_count    = 0x9dedc; /* 0x9dec4(browser) has built the Artists table and reads its count; r4 the browser;
                                   ldreq r0, [r4, #0xc50] (3.1.1 0x71598) */
site_artist_choose   = 0xb263c; /* 0xb2620(browser, row), choosing an Artists row, checks it against the count in
                                   r0; r4 the browser; cmp r0, r1 (3.1.1 0xc55b0) */
site_keep_artist     = 0x114358; /* the keep test has read the track's artist, to compare with the chosen artist at
                                   browser + 0x228: the text at [sp + 8], its length in units at [sp + 4]; r5 the
                                   browser, r4 the entry; ldrh r3, [r8, #0x28] (3.1.1 0x4e0c8) */

/* Up Next (ticket 0260). 1.3's player is a play list editor: the word apple_player holds it once something has played,
 * a 0x90-byte object (vtable 0x66cad4) whose + 4 is the playing queue and + 0x14 the playing position, and which
 * locks its + 0x1c around each change. An entry links to the next and previous entries at + 8 and + 0xc and holds its
 * list at + 0 and its track record at + 0x20, as on 3.1.1. A list's root at + 0x28 counts its tracks in the halfword
 * at + 0x32 (3.1.1: + 0x24, + 0x2e) and its flags at + 0xec have bit 0 for a shuffled list (3.1.1: + 0xe4). */
apple_player         = 0x1081d9cc; /* a word: the player, or 0; 0x196418 makes it when it is 0 */
apple_player_entry   = 0x235a54; /* (player, position) -> the queue's entry at that position in its play order: list
                                    order, or the shuffle order when the queue is shuffled */
apple_player_add     = 0x19602c; /* (player, browser, row, list, order, filter): the player's vtable + 0x10, under its
                                    lock, 0x2358fc: adds the row's song of the browse list, or every song it keeps for
                                    row -1, to the end of the queue, through 0x92bbc and 0x9388c, as Apple's add to
                                    On-The-Go 0xcd494 adds to On-The-Go (3.1.1's apple_add_row and apple_add_all) */
apple_hold_add       = 0xadbb8;  /* (browser, row): Apple's add to On-The-Go, which the core's Options hook holds */
apple_play_order     = 0xa00d0;  /* (browser) -> the order the browse list is walked in (3.1.1 0x79418) */
apple_browse_songs   = 0xcc7a8;  /* (browser): lists the songs of the chosen album or artist at browser + 0xc88, their
                                    count at + 0xc90, unless they are listed; 0xcd494 counts an add of all with it */
apple_list_remove    = 0x95958;  /* (entry) -> 0: unlinks the entry from its list and its track, takes it off the
                                    counts and frees it (3.1.1 0x515e0, apple_remove) */
apple_list_changed   = 0xad504;  /* (list): tells the list's observers it changed, as the editor does after a remove */
apple_function_audiobooks = 0x1038; /* 4152; 0x812, Music > Audiobooks, the item's action */
site_append          = 0x93504;  /* Apple's copy is about to insert an entry: (entry, list, position, 0), position 0 for
                                    the end or {root, the entry to go after}; push {r4-r8, lr} (3.1.1 0x47ea4) */

/* Chapters (ticket 0260). A track's kind 17 chapter list is the chapter object at [track + 0x10] + 0x14, the track's
 * extension, which 0x88bc0 makes when the track needs one (3.1.1: track + 0xa8). The path of a track's file, from
 * after ":iPod_Control:Music:", with backslashes, is at track + 0xb8, 35 characters at most (3.1.1: + 0xb0). The
 * audio object is the main browser's + 0xca0, then + 4, as 3.1.1's is the manager's [+ 0], then + 4; its + 0x2a4 is
 * set while something plays, its + 0x2778 is the position in ms, and its + 0x2a8 the playing item, whose flag
 * 0x20000000 marks chapters from a database list (3.1.1: + 0x2ac). 1.3's player reads no QuickTime chapter track. */
apple_chapter_count  = 0x90ce0;  /* (object) -> its chapters, loading its list from 'name' atoms on first use */
apple_chapter_start  = 0x90c74;  /* (object, n) -> chapter n's start in ms, n from 0 (3.1.1: from 1), or 0 */
apple_chapter_name   = 0x90968;  /* (object, ms, 'name', 0, bytes, buf): the name of the chapter at ms, buf[0] the
                                    length and then the units, as 0xac32c asks for it */
apple_play_row       = 0xabb98;  /* (browser, row, 0): Select on a row: the browse list becomes the player's queue
                                    and the row plays (3.1.1 0xa781c, two arguments) */
apple_play_seek      = 0xacfe0;  /* (audio, ms): plays from ms (3.1.1 0xa9c14). Until the item that starts has
                                    loaded (apple_audio_ready) it only sets the position, which the load resets */
apple_audio_ready    = 0x10d9f8; /* (audio) -> 1 once the playing item has loaded: + 0x2994 bit 3 and a duration */
apple_audio_chapters = 0xac2c0;  /* (audio, &count) -> 0 and the playing item's chapters, or an error (3.1.1 0xa80ac) */
apple_audio_chapter  = 0xac3c0;  /* (audio, &index, &start) -> 0 and the playing chapter, from 0, and its start
                                    (3.1.1 0xa81a8) */
apple_seek           = 0x121004; /* (file, 0, offset as 64 bits, whence) -> the position as 64 bits, or a negative
                                    error; whence as 3.1.1's: -1 from the start, 0 from here, 1 from the end */
apple_function_now_playing = 0x1096; /* 4246; 0x7dc, the main menu's Now Playing item's action */
site_np_counter      = 0x1e8868; /* Now Playing's string provider, the browse object's 0x1e804c, has formatted the
                                    counter, 'Str ' 0x63c3, "3 of 12", into r5 + 0x40, 64 bytes before + 0x80; r5
                                    the browse object; add r0, r5, #0x40 (3.1.1 0x74f0c) */
site_np_elapsed      = 0x1e87cc; /* the provider is asked for the elapsed time, 'Str ' 0x63c0; r5 the browse
                                    object; add r2, sp, #4 (3.1.1 0x74e74) */
