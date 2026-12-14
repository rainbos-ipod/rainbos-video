# Research: the RainbOS core's address map on the Video

> **Findings only.** Measured read-only from Apple's Video 1.3 `osos` and the 4G mono's 3.1.1 `osos`, with prior art
> read as evidence. Nothing in this file is a design decision. It feeds
> [0181](https://github.com/rainbos-ipod/rainbos-tracker/blob/main/multi-model/0181-repos-sdk-and-catalog-for-several-models.md),
> which decides how the core and SDK serve several models.

Ticket: 0177 (map 0170), on the layout of [video-firmware-layout.md](video-firmware-layout.md) (ticket 0172). Written
in rainbos-4g and moved here when this repository was created (ticket 0241); "the core" in the tables below is
rainbos-4g's 4G core, whose entries the 3.1.1 column gives. [What 0241 found](#what-0241-found) adds what porting the
core showed.
Session 2026-12-13, read-only; no player attached. Finished by ticket 0240 on 2026-12-14, also read-only, with no
player; rows it changed say "0240", and [what 0240 found](#what-0240-found) sums them up. Marks as in
[other-portalplayer-projects.md](https://github.com/rainbos-ipod/rainbos-4g/blob/main/docs/research/other-portalplayer-projects.md): **V** we checked it against Apple's image, **R**
reported by prior art and not checked by us. A note that says "inferred" reads a role from code we did not trace to
the end. Every address is an `osos` offset, which is also where the code runs (the alias at 0).

## Answer

**One map serves the 5G and the 5.5G.** The `osos` of `Firmware-13.6.3` (5G, the same file as `Firmware-20.6.3`)
and of `Firmware-25.6.3` (5.5G) hold the same bytes from `0x0` to the end of Apple's code at `0x7358c4`; only the zero
padding after it differs (`0x13c` bytes on the 5G, `0x73c` on the 5.5G). So every address below is the same on all
three builds. **V** (byte comparison of the extracted images, this session).

**Of the core's 204 entries, the 153 the Video needs now have a checked answer, apart from four.** After 0240,
147 are checked against the image: 138 with a 1.3 address and 9 that 1.3 has no counterpart for, each with the
code that shows it. 2 more are names in the core's comments that it never calls. 4 are still unmatched: the WAV
decoder's bytes-left sum, the list's row select, the read-ahead's block count and the holder of the ATA device.
0177 had left 109 checked, 4 on iPod5.5Firm's word, 2 with a lead, 33 not found and 5 not looked for. The 51 entries
for features the Video already has (Quick Scroll, Album Art, Gapless, Long Names, Lyrics) were not looked for, 16 of
them with a lead from iPod5.5Firm. The counts by group are in [coverage](#coverage).

**1.3 is the same code base as 3.1.1, two years on.** Most library code survives with the same shape: the
database, the play lists, the string pools, the shuffle, the MP4 parser, the EQ loader and the script VM's value
handling all match instruction for instruction once registers and structure offsets are allowed to differ. What
changed is around them, and it costs the core more than new addresses:

- **Files are objects, not descriptors.** `0x120ee0` opens `(volume, path, mode, block bytes)` and returns a
  pointer to a C++ file object; read, write, seek and close take that pointer. The volume is a small number, 0 in
  Apple's own path records, so there is no "current volume" call. A folder is listed with a C++ iterator the caller
  allocates (0x1e45d4, 0x1e42d4, 0x1e4720), not with descriptor calls.
- **Script IDs collide.** On 1.3 the TCmd program's implicit functions run from ID 3961 (`0xf79`) to 5009 and its
  native globals from 5010 to 5092 (V: the lookup's range table at `0x4fd740`, and ipod-enhanced's
  `script_globals.py`, R). RainbOS's extension IDs from `0x1000` (4096) and list IDs from `0x1040` land inside
  Apple's functions. The base must move above 5092.
- **Hook sites hold other registers and other instructions.** The core's stubs replay the instruction they
  replace; on 1.3 several of those differ (`add r0, sp, #0x60` for `#0x64`, `ldr r0, [sp]` for `ldr r0, [sp, #4]`),
  and the global lookup's exit, the hold-Select add and the unmount have different shapes. Each stub must be
  re-written against 1.3, and `build.py`'s fixes re-encoded with 1.3's registers.
- **Structure offsets moved.** The music manager's database pointer moved from `+0xa70` to `+0xcf8`, the order
  caches start at `+0x2fc` not `+0x264`, the EQ block's flags are bytes at `0x40000fe4`, the wheel driver shifts its status
  right by 26 where 3.1.1 shifts by 27, the heap object has a different layout. Every offset in `core/*.c` needs its own check.
- **The UI layer is different.** 3.1.1's natives are thunks through vtable offsets; 1.3's natives are C++ pointers
  to virtual members, and its vtables hold absolute addresses. The screen-controller natives `list.c` calls exist
  with the same signatures, but their member numbers moved (the controller's by 0x11 or 0x12, the list's by 0x13
  and 0x1d), and all resource IDs differ (1.3's are in the `0x5f00` to `0x761d` range and negative numbers).
- **The crash screen cannot draw the same way.** 3.1.1's crash screen writes the LCD bridge at `0x70003000`; the
  Video's LCD sits behind the Broadcom BCM2722 (R, iPod5.5Firm `cover-flow.md`; Rockbox).

## How it was done

- The three `osos` images were cut from the stock binaries in `~/ipod-research/video/stock/` and
  `~/ipod-research/4g-mono/stock/Firmware-4.3.1.1` with the offsets 0172 measured (`0x4600` and `0x5000` for the
  Video, `0x4600` for the 4G), into a scratch folder outside every repository, since deleted.
- Capstone 5.0.7 (pip, in a venv in the scratch folder) disassembled both images whole. Ghidra is not installed.
- A function matcher paired 3.1.1's functions (7,588 `bl` targets) with 1.3's (12,442): unique bodies first
  (exact, then with branch offsets, literals and immediates masked), then unique sets of literal constants and
  strings, then by aligning each matched pair and pairing the callees at aligned `bl`s, then by filling gaps between
  matched neighbours in link order. It paired 1,774 functions. Its output was a lead: it mismatched branch veneers
  and some small functions, so no row rests on it alone. Each row marked V was read side by side against 3.1.1.
- Where the matcher had nothing, 1.3 was searched for 3.1.1's instruction pattern (for example the global lookup's
  not-found store of `0x80000001`, the new-function's 0x54-byte allocation, the shuffle's swap loop), for its
  constants (`0x8000023a`, `'VMax'`, `0x40000fe4`), or from iPod5.5Firm's and ipod-enhanced's named addresses, then
  checked the same way.
- iPod5.5Firm is GPL-2.0-or-later: only its addresses and descriptions were used, as leads. ipod-enhanced (MIT)
  was read for its 5.5G target's addresses; none of its code was copied.
- 0240 worked the same way, with capstone 5.0.7 and unicorn in a venv in `~/ipod-research/video/work/0240/`, since
  deleted, and no Ghidra. It used four more routes:
  - **The native tables.** 1.3 has 3.1.1's native machinery: the class records at `0x4fee68` (63 classes, IDs
    `0x27` to `0x65`), the member descriptors at `0x4fd8b0`, the static table at `0x4fd7d8` and the instance table
    through the word at `0x4fd8ac`. That table, at RAM `0x10821690`, is filled at boot by `0x25aea0` from
    `0x4fc9e0`; running `0x25aea0` under unicorn gave its 900 entries. Members were paired with 3.1.1's by their
    signature strings, which line up one to one in classes `0x29` and `0x2a` with one or two inserted members. A
    virtual member's slot was then read from the class's vtable, found through its commander-ID getter (`0x25462c`
    returns `0x2380`, `0x2539d8` returns `0x5e00`).
  - **Call-site alignment.** A function that calls a checked 1.3 address where 3.1.1's twin calls the 3.1.1
    address takes that role (the chapter calls from `0xac2c0`, the player's getter from `0x111378`).
  - **Constants.** `'trch'` led to the track cache, `'yplt'` to the play lists, 102,400,000 and 1,024,000 to the AAC
    seek, `"Notes/"` to the folder walk.
  - **Data.** The scatter table at `0x84058` places the fast-RAM image at `0x71619c`.

## The map

Columns: the core's name for the entry (from rainbos-4g's `sdk/apple.ld`, `core/build.py`, `core/hooks.S` and `core/*.c`; names
without an `apple_` or `site_` prefix are this note's), its 3.1.1 address, its 1.3 address, where the 1.3 address
came from (**5F** iPod5.5Firm, **IE** ipod-enhanced, **new** found here), and the mark. "none" means 1.3 has no
counterpart or it was not found; the note says which.

### Core hook sites (build.py `HOOKS`) and what they sit in

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `hook_boot` | `0xd31b8` | `0xb4a68` | 5F | V | the database load 0xb4a64 (5F), after its push: mov r4, r0, r0 the library; same prologue as 0xd31b4 |
| `site_parse_start` | `0xd31b4` | `0xb4a64` | 5F | V | the load's first instruction |
| `parse_driver` | `0xd31b4` | `0xb4a64` | 5F | V | see hook_boot |
| `hook_import` | `0xb7420` | `0xafd1c` | 5F | V | the iTunesDB importer 0xaf930's exit: add r0, sp, #0x60 (stock 3.1.1 has #0x64), then the file close 0x8f184 |
| `hook_event` | `0x7cdec` | `0x151738` | new | V site, R task | the event loop 0x151714 after its receive 0x151bc4: ldr r5, [r4, #0x20] (3.1.1: ldr r4, [r5, #0x20]); which tasks run it not checked |
| `site_event` | `0x7cdf0` | `0x15173c` | new | V | cmp r5, #0: the handler table is in r5, not r4 |
| `event_loop_fn` | `0x7cdc4` | `0x151714` | new | V | see hook_event |
| `hook_lookup` | `0x94b7c` | `0xd63d0` | IE | V | the global lookup 0xd6220 (same body as 0x949d0) at its not-found exit: mov r1, #0x80000001; slot r8, found flag pointer r4, r5 0; two paths reach it, the tag check at 0xd6238 with r0 still tagged and the search's end with r0 untagged, and r6 is not set on the first; the stub must be rewritten |
| `global_lookup_fn` | `0x949d0` | `0xd6220` | IE | V | inline tag test replaces the call 0x12f410 |
| `global_lookup_tag` | `0x12f410` | none | new | V | inlined in 0xd6220 |
| `hook_resource` | `0x755d8` | `0x21f2a4` | 5F, IE | V | the chain lookup 0x21f254 at its exit: ldr r0, [sp] (3.1.1 keeps the result at sp + 4); r5 the type, r6 the ID; vtable slot + 0x5c, not + 0x50 |
| `resource_lookup_fn` | `0x75584` | `0x21f254` | 5F, IE | V | (provider, type, ID); 5F agrees |
| `hook_eq_precut` | `0x1059bc` | `0x23ff74` | 5F | V | the EQ loader 0x23fe3c (5F) before it marks the block ready: mov r0, #1, then strb r0, [r6, #1]; r6 the block 0x40000fe4, r7 the engine object; the block's lock, ready and stage flags are bytes, not words, so eq.c's block layout must be re-measured |
| `eq_loader` | `0x105884` | `0x23fe3c` | 5F | V | as 0x105884: waits on the lock, copies five stages, negates a1 and a2 |
| `hook_artists_recount` | `0xe049c` | `0x1e97c0` | new | V | after its push: mov r4, r0 |
| `hook_about_version` | `0x766c4` | `0x9eeac` | 5F, IE | V | the About version 0x9ee70: 0x188edc then 0x188d94 have formatted the version as a C string at sp + 0x24 in a 100-byte buffer; mov r2, #0xff (the same instruction as 3.1.1) |
| `site_about_version_counted` | `0x766d4` | `0x9eebc` | 5F, IE | V | 0x92948 has copied it to a counted string at sp + 0x88; mov r1, r4, before 0x934c4 |
| `about_fmt` | `0x128b4c` | `0x188edc` | 5F | V | formats the version (then 0x188d94 adds the stage letter, 5F) |
| `about_conv` | `0x465d0` | `0x92948` | 5F | V | C string to counted string |
| `hook_dsp_out` | `0x115c1c` | `0x24ac78` | new | V site, R core | settled by 0240. The decoder step 0x24ab48 has the shape of 3.1.1's chain 0x115b68: the decoder's vtable + 0x1c (3.1.1: + 0x18), the EQ test 0x84604 and the EQ 0x2403c4 on [+ 0x2e5c], the level meter 0xc0b8c, then the format step 0x249bc4 (same body as 0x113d5c; 0x249d40 turns bytes into frames). mov r6, r0 after that step is 3.1.1's mov r4, r0: the slot in sl, its length in bytes in r0. 0177's candidate 0x24ac30 sits before the format step. Which core runs 0x24ab48 (called from 0x23fd48 in 0x23fc50) is not checked |
| `dsp_chain` | `0x115b68` | `0x24ab48` | 5F | V | checked by 0240, see hook_dsp_out; 5F: the decoder step that calls the EQ for each 0x100 frames |
| `hook_unmount` | `0xbb804` | `0xb03fc` | new | V | settled by 0240. Disk mode's unmount loop 0xb03fc has no volume lookup, and 0xb0418 branches back to 0xb0400, so 0177's candidate would run on every 1 ms retry; 3.1.1's site runs once, before its loop. The entry, push {r4, lr}, is the only place that runs once; the stub must replay the push, as hook_hold does |
| `unmount_fn` | `0xbb7fc` | `0xb03fc` | new | V | as above |
| `hook_hold` | `0xb1cd4` | `0xadbb8` | 5F | V site, mechanism inferred | push {r4, lr}, not 3.1.1's push {r1-r7, lr}; the stand-in r0 that makes 3.1.1's add return at once does not carry over, since 0x9bb98 reads the browser before any check |
| `hold_add_resume` | `0xb1cd8` | `0xadbbc` | 5F | V | after the push |
| `vector_undef` | `0x4` | `0x4` | new | V | b 0x1a8 (0xea000067); Apple's handler calls 0x90494 with kind 1, as 3.1.1's calls 0x3b604 |
| `vector_prefetch` | `0xc` | `0xc` | new | V | b 0x1c0 (0xea00006b), kind 3 |
| `vector_data` | `0x10` | `0x10` | new | V | b 0x1d8 (0xea000070), kind 4 |

### Files, memory and resources

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `apple_current_volume` | `0xa2b60` | none | new | V | none: Video open takes a volume number; Apple's path records hold 0 (0xe468c), 0xa449c passes it |
| `apple_open` | `0xa33d4` | `0x120ee0` | 5F | V | (vol, path, mode, block bytes); call-graph from 4G caller 0x93974 to Video 0xa44d8; 0xa449c maps mode 1 read, 2 or 3 read-write; returns a file object pointer, not a small fd; 5F chain agrees |
| `apple_read` | `0xa34a8` | `0x120f9c` | 5F | V | (file, buf, len) -> bytes or negative; calls the file class read 0x225594 |
| `apple_write` | `0xa38e4` | `0xbfe74` | new | V | (file, buf, len); calls 0x225aec |
| `apple_close` | `0xa2188` | `0xbfe20` | new | V | (file); calls the object's vtable +4 |
| `apple_opendir` | `0xa3790` | `0x1e45d4` | new | V | 0240. No descriptor call: 1.3 lists a folder with a C++ iterator of 0x44 bytes the caller provides (vtable 0x670e1c). 0x1e45d4(iterator, path, recurse, volume) takes a C string, 0x1e4680 the same with a string object. The Notes reader's walk 0xc9fa0 (called from 0x13da34 with "Notes/") uses it with volume 0 and recurse 0. Underneath, the volume's vtable + 0x3c opens, + 0x40 reads and + 0x44 closes |
| `apple_readdir` | `0xa2970` | `0x1e42d4` | new | V | 0240. (iterator, &name, &flag) -> 1 and the next name in a string object {vtable 0x676a18, char pointer}, 0 at the end; 0x1e430c is the full form with four more outputs. The name is a heap copy that the caller frees with 0x2247bc; UTF-8 inferred |
| `apple_closedir` | `0xa2a90` | `0x1e4720` | new | V | 0240. (iterator): the destructor; it does not free the iterator's 0x44 bytes |
| `apple_seek` | `0xa3588` | `0x121004` | 5F | V addr, R whence | (file, ?, pos low, pos high, whence on the stack); calls the file class seek 0x2258a4; 5F gives whence 0 start, 1 current, 2 end |
| `apple_file_tell` | `0x39d90` | `0x8f2f8` | new | V | same shape as 0x39d90: the flag at file + 5, the 64-bit position at + 0x28 (3.1.1: + 0x20); this is the layer of 5F's C file functions (0x8f38c open, 0x8f184 close) |
| `apple_resource` | `0x72a88` | `0x21f3dc` | 5F | V | same shape as 0x72a88: context from 0x101800, [+0x30], then the chain lookup 0x21f254 |
| `apple_alloc` | `0xd97b8` | `0x11ca20` | 5F | V | (bytes, flags); 0x25a974 is the flag-2 wrapper (5F) |
| `apple_free` | `0xd9a50` | `0x25a8f4` | new | V | cmp r0,#0; movne r1,#2; bne 0x11ab70: same as 0xd9a50 |

### The script engine and the list natives (list.c)

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `apple_new_function` | `0x12e894` | `0xcf288` | new | V | same shape as 0x12e894: alloc 0x54 bytes (0x120cbc), init 0x1278d8 with six arguments, free 0x11c794 on failure |
| `apple_store_ref` | `0xe7658` | `0x15ffd8` | IE | V | ldr [r0]; cmp r0,r1; beq; release 0x15fe94; store; tail call retain 0x15ff14, as 0xe7658 (release 0x4faa0, retain 0x8b180); 0x4faa0 to 0x15fe94 by call graph |
| `apple_find_global` | `0x94bd0` | `0xfc140` | new | V | same body as 0x94bd0: the lookup, then 0xcf0dc when not found |
| `apple_call` | `0x12e068` | `0xd466c` | new | V | same body as 0x12e068: context [0x108c8788 + 0x2c], frame of nargs + 2 (0xcbb18), pushes with 0x11a2c8, runs 0x122b28 |
| `apple_title` | `0x1b848` | `0x1d2974` | new | V | 0240. Member 0x71 of class 0x29 (3.1.1: 0x60), the same signature; 1.3's natives are pointers to virtual members, so this is the controller's vtable 0x66fe10 + 0xc8 (the subclass 0x66a510 keeps it). Same shape as 3.1.1's 0x9ac9c: the provider to its commander (0x1d3050), then vtable + 0xcc |
| `apple_title_save` | `0x1ba10` | `0x1d29bc` | new | V | 0240. Member 0x72 (0x61), vtable + 0xd4. Same shape as 0xc3920: the object at [0x1081da80 + 0x14] (3.1.1: 0x1041a200), its vtable + 0x70 and + 0x74 (3.1.1: + 0x64) |
| `apple_clear_key` | `0x1b9e0` | `0x1d2218` | new | V | 0240. Member 0x7e (0x6c), vtable + 0x104. As 0xc3670: the binding table at controller + 0x28 (its vtable + 0x44, 3.1.1: + 0x40), a 0x1c-byte record from 0x1fd684(record, phase, entry), handed to vtable + 0x18c |
| `apple_on_key` | `0x1b964` | `0x1d27f8` | new | V | 0240. Member 0x7c (0x6a), vtable + 0xfc. As 0xbada8: the handler goes to entry + 4 + 4 x phase, and phase 1 sets the repeat flag (0x1ac094). The signature's second type byte is 06, 3.1.1's 07 |
| `apple_on_enter` | `0x1b924` | `0x1d27e8` | new | V | 0240. Member 0x88 (0x76), vtable + 0x140: calls vtable + 0x13c (0x1d2eb4) with flag 0, as 0x1b924 reaches + 0x120 through + 0x124 |
| `apple_on_return` | `0x1ba9c` | `0x1d2768` | new | V address, R store | 0240. Member 0x8c (0x7a), vtable + 0x15c: hands the handler to the object at controller + 0xe0, its vtable + 0x5c. 3.1.1's 0xcbc9c stores it in the top screen node (+ 0x104, then + 0x14); 1.3's store was not traced |
| `apple_list_header` | `0x1bad8` | `0x19e790` | new | V | 0240. Member 0x9d of class 0x2a (3.1.1: 0x8a), the same signature; the list's vtable 0x66cedc + 0xc8 (the subclass 0x66fa6c keeps it): (list, view) -> 0x19ef30(list, [list + 0x18], view) |
| `apple_list_row` | `0x1b758` | `0x19ec7c` | new | V | 0240. Member 0xc7 (0xaa), vtable + 0x160: the screen view at list + 0x28 (3.1.1: + 0x24), its list view by kind 0x1700 through 0x222dd0, then the highlight at + 0xa8 (3.1.1: + 0x90) through its vtable + 0x138 (0x257260); -1 when there is none |
| `apple_artists_count` | `0xe0498` | `0x1e97bc` | new | V | the JS browser's Artists count: 0x9dec4 (5F: builds the Artists list), count + 1 at + 0xcc (3.1.1: + 0x150c), then vtable + 0x54 with 'VMax' 0x6385 (3.1.1: + 0x48) |
| `apple_browse_mode` | `0xe2dac` | `0x1e7628` | 5F | V | same switch on 0 to 6 as 0xe2dac; 5F: Artists uses mode 1 |
| `apple_view_find` | `0x5d4e4` | `0x222dd0` | 5F | V | the type test through the view's vtable, slot + 0x14 (3.1.1: + 0x10); 5F: slot + 0x14 is a type test |
| `apple_list_select` | `0xc60ac` | none | - | not found | 0240. The list view keeps its highlight at + 0xa8 and answers the row through the highlight's vtable + 0x138 (V, see apple_list_row). No function with 3.1.1's shape (the highlight's setter, then the view's redraw) was found. The highlight's + 0x140, which 0x1c0a68 and 0x23b024 call with a row, returns a flag and is not the setter |

### Music database and Album Artists

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `apple_read_string_element` | `0xb8880` | `0x10db84` | 5F | V | checked by 0240. A wrapper that reorders its six arguments for 0xf4340, which has 0xb8880's body: the 16-byte element header (0xbfa84), the flag byte at stream + 0x400d7 (3.1.1: + 0x40083), the kind 1 test |
| `apple_pool_text` | `0x76c90` | `0x9f0c4` | 5F | V | matched body (ratio 0.96) |
| `apple_hold_pools` | `0x98b48` | `0xa7200` | 5F | V | matched body (ratio 0.89); 5F: lock of the string pools |
| `apple_release_pools` | `0xdfa74` | `0xb9f20` | 5F | V | matched body (ratio 0.89); 5F: unlock |
| `apple_browse_list` | `0x6bdac` | `0x9bb98` | 5F | V call site, role inferred | (browser): what 0xadbb8 passes as the list; 5F calls it the browser's track database |
| `apple_browse_node` | `0x6e4ac` | `0x9c8e4` | 5F | V | same body as 0x6e4ac; the root at + 0x28 (3.1.1: + 0x24), its count at + 0x30 (+ 0x2c); 5F agrees |
| `apple_browse_keep` | `0x4e028` | `0x1142a8` | 5F | V | the browse filter, aligned from 3.1.1's caller 0x472f0 at Video 0x92c28; 5F: (browser, entry, 0), artist at + 0x228 |
| `apple_record_artist` | `0x78604` | `0x9f904` | 5F | V | matched body (ratio 0.85); 5F: the Artist text of a track |
| `apple_browse_nth` | `0x6e400` | `0x9c838` | 5F | V | same body as 0x6e400 (ratio 0.98); 5F agrees |
| `site_import_tracks` | `0xb6748` | `0xd7888` | 5F | V | the track reader (5F), called once per load; first instruction push |
| `site_import_kind` | `0xb6c14` | `0xd7e3c` | 5F | V | cmp r5, #0x1f: the kind is in r5 and the switch covers 32 kinds (3.1.1: cmp r0, #0x11 in r0); the frame keeps the header length at sp + 0x410, the total at + 0x414 and the kind at + 0x418, as 3.1.1 |
| `site_import_skip` | `0xb6ec4` | `0xd81ec` | 5F | V | the skip of an element the reader does not keep: the same frame words, then the skip 0xdc6a8 (3.1.1: 0x316ac); 5F: types 10, 15, 18, 21, 22, 24, 25 and 27 to 31 come here; the default case 0xd8204 skips too |
| `site_artist_row_name` | `0x6e60c` | `0x9cabc` | 5F | V address, role inferred | 5F: the artist name of row i (library + 0xc48, artists' pool db + 0xe0); the entry, push {r4, lr}, not 3.1.1's mov r3, #0 |
| `site_artist_count` | `0x71598` | `0x9dedc` | new | V | the Artists count reads [r4 + 0xc50] here, in 0x9dec4; other readers of + 0xc50 not listed |
| `site_artist_choose` | `0xc55b0` | `0xb263c` | 5F | V | 0xb2620 (5F: selects a row) compares the row with the count [r4 + 0xc50] (3.1.1: + 0xa90): cmp r0, r1 |
| `site_keep_artist` | `0x4e0c8` | `0x114358` | 5F | V | the filter 0x1142a8 has read the track's artist with 0x9f904 (text at [sp + 8], units at [sp + 4], as 3.1.1): ldrh r3, [r8, #0x28]; the chosen artist is at browser + 0x228 (5F), 3.1.1's manager + 0x270 |

### Shuffle fixes and Album Mix

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `shuffle_bug3_loop` | `0x4b884` | `0x946c8` | 5F | V | the album shuffle in 0x94440 (5F's music shuffle; 3.1.1's 0x4b5cc): the same loop to 0x946fc, swapping work[k] with work[j] counted from the album's start, so Bug 3 is there; the work list is in r6, not r5, and the str moved below the sub |
| `shuffle_random_index` | `0xa6e28` | `0xe5978` | 5F | V | random index (5F): guarded one-time seed at [0x1081e044] bit 0, state 0x1081e048, Park-Miller in 0xaf4b4, n cut to 16 bits |
| `shuffle_bug2_seed` | `0xa6e34` | `0xe59a0` | 5F | V code, R effect (5F) | the seed call bl 0xa501c (to 0x55c, A xor B << 16 of 0x60006038), stored unchecked at [r4 + 8], so a seed of 0, 0x7fffffff or 0x80000001 can stop the generator as on 3.1.1 |
| `shuffle_seed_read` | `0x93f1c` | `0x55c` | 5F | V | via the branch 0xa501c |
| `site_shuffle_albums` | `0xd0b30` | `0xb4124` | 5F | V | starting a shuffled play list, 0xb40c4 (5F): the Video loads + 0x92 into r2 first (0xb411c) and + 0x93 into r3 second (0xb4120), the reverse of 3.1.1, so the site that sees both is mov r0, r4 before bl 0x94440; the hidden + 0x93 mode reaches the shuffle as on 3.1.1 |

### EQ: pre-cut, fast EQ and Custom EQ

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `eq_veneer` | `0x208f0` | `0x845ac` | new | V | ldr pc, [pc, #-4] to the fast-RAM EQ 0x40000ed0 (5F: image copy at 0x71706c) |
| `eq_veneer_lit` | `0x208f4` | `0x845b0` | new | V | the word 0x40000ed0 that fast EQ would repoint |
| `eq_iram_a_img` | `0x33c348` | `0x7163b0..0x716564` | 5F | V | checked by 0240. The stage 0x7163b0 to 0x7164c4 (fast RAM 0x40000214, scratch 0x40000320) and the scaling copies after it to 0x716564 (0x400003c8): 436 bytes |
| `eq_iram_b_img` | `0x33c8e0` | `0x71706c` | 5F | V | checked by 0240. The EQ entry, fast RAM 0x40000ed0 to the block's end 0x40000fb8, 232 bytes: it returns unless the rate is 44,100 or 48,000 and there are at most 0x100 frames, takes the lock at 0x40000fe4 and uses the work buffer 0x40001154 |
| `eq_iram_block` | `0x33bf14` | `0x71619c` | new | V | 0240. The fast-RAM image: 0xfb8 bytes copied to 0x40000000 and 0x59c bytes zeroed after them, from the scatter table at 0x84058. 0x7163b0 - 0x214 and 0x71706c - 0xed0 both give 0x71619c |
| `site_eq_presets_made` | `0x98134` | `0xa6da8` | 5F | V | 0xa6d34 (5F) has made Apple's presets (0xa6bd0) and the unnamed one (0xd83d0) and set + 0xbf2: mov r0, r5, as 3.1.1's 0x98134; r4 the library, presets from + 0xbec |
| `apple_eq_preset_add` | `0xbaa5c` | `0xd83d0` | 5F | V | same body as 0xbaa5c (ratio 0.96); 5F agrees |
| `apple_eq_preset_find` | `0x64504` | `0xe07f4` | 5F | V | same body as 0x64504; the preset list at + 0xbec (3.1.1: + 0xbbc); 5F agrees |
| `apple_eq_preset_choose` | `0xc5cf0` | `0xb274c` | new | V | 0240. Same body as 0xc5cf0: walks the presets from + 0xbec (3.1.1: + 0xbbc) comparing names (0xa382c), copies the values (0xbfad4), applies them to the player [library + 4] with 0xace48 (5F's lead), copies the name to player + 0x14, sets bit 8 of player + 0x2764 and calls 0xbb0f4. Callers 0xad144, 0xb2fc4, 0xd1f48 |

### WAV fix

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `wav_bytes_left` | `0x4f09c` | none | - | not found | Not found by 0177 or 0240. No 1.3 function has 0x4f05c's shape. Every 'WAVE' constant in 1.3 belongs to code that is not the player's decoder: the voice recorder's header writers 0xd5598 and 0x159f8c (vtable 0x669a50) and the track-info parser 0xc4c7c (file types 1 to 3 from 0xd0664). 1.3's decoders keep their decode methods in fast-RAM overlays (the AAC decoder's vtable 0x66bec0 points at 0x40008bec to 0x40008cec), and the WAV decoder's class and overlay were not identified |

### Long audiobook fixes

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `ab_mdhd_case` | `0x13576c` | `0x22bbd8` | new | V | the MP4 parser's mdhd case: reads 0x18 bytes with 0x228a68, version byte at 0x22bbe8, timescale to track + 0x40 and duration to + 0x44, as 3.1.1 |
| `ab_mdhd_branch` | `0x135774` | `0x22bbf0` | new | V | bne 0x22bc5c: any version but 0 is refused, so the version 1 limit is there |
| `ab_mdhd_refuse` | `0x1357e0` | `0x22bc5c` | new | V | mvn r0, #3 (-4), shared with the hdlr case as on 3.1.1 |
| `ab_mdhd_fail` | `0x1357e4` | `0x22bc60` | new | V | the -4 return path; 3.1.1's short-read failure has its own exit |
| `ab_mdhd_loop` | `0x135848` | `0x22bc3c` | new | V | after the version 0 path: add r6, r6, #0x18, b 0x22bcc0 (bytes counted in r6, not r9) |
| `ab_parser_read` | `0x141be0` | `0x228a68` | new | V | (file, buffer, bytes); 81 callers in each build |
| `udiv64` | `0x13f08` | `0x7a924` | new | V | matched body (ratio 0.90) |
| `ab_chapter_reader` | `0x11561c` | `0x22a680` | new | V | the chapter reader, same body as 0x11561c: the 127-chapter cap and the integer timescale / 1000 are both there |
| `ab_chapter_store0` | `0x115678` | `0x22a6e4` | new | V | str r6, [r8, #0x20]: the first start, 0 (3.1.1: str r7, [r5, #0x20]) |
| `ab_chapter_cap1` | `0x1156cc` | `0x22a738` | new | V | cmp r0, #0x7f |
| `ab_chapter_cap2` | `0x1156d8` | `0x22a73c` | new | V | rsbgt r7, r5, #0x7f |
| `ab_chapter_ms_site` | `0x1156ec` | `0x22a74c` | new | V | the conversion: [r8 + 0x14] / 1000 through 0x7d024, then float calls to 0x22a770 (3.1.1: 0x1156ec to 0x115708) |
| `ab_chapter_ms_resume` | `0x11570c` | `0x22a774` | new | V | add r6, r6, r0 |
| `ab_chapter_store` | `0x115714` | `0x22a77c` | new | V | add r0, r8, r0, lsl #2 then str r6, [r0, #0x20] at 0x22a784, one instruction apart |
| `ab_chapter_copy_fn` | `0x105aa8` | `0x22a144` | IE | V | copies the parser's starts for the track, same body as 0x105aa8; the parser's object is 0x149fa2a4 (3.1.1: 0x1451e030) |
| `ab_chapter_copy` | `0x105ac8` | `0x22a164` | new | V | mov r1, #0, the loop |
| `ab_track_copy_fn` | `0x131f20` | `0x278018` | IE | V | same body as 0x131f20 |
| `ab_track_copy_cap` | `0x131f38` | `0x278034` | new | V | mov r2, #0x7f |
| `ab_track_copy_lit` | `0x131f5c` | `0x278054` | new | V | the table 0x149f7968 (3.1.1: 0x14514ee0) |
| `ab_player_getter` | `0xdc76c` | `0x111348` | new | V | 0240. The same role, reached the same way (0xac460 calls 0x111378, as 0xa825c calls 0xdc8a4), and the same 'yplt' test, but it stores the item at 0x10882624 and a count of 0 at + 4 and copies no table. Its three readers (0x10beb8, 0x10df38, 0x111378) find no chapters there |
| `ab_player_cap` | `0xdc808` | none | new | V | 0240. Does not exist: 0x111348 copies nothing, so 1.3 has no 128-entry cap |
| `ab_player_lit` | `0xdc840` | none | new | V | 0240. Does not exist: the static at 0x10882624 holds only the item and a count of 0 |
| `ab_aac_seek_ms1` | `0x351bdc` | none | new | V code, effect not measured | 0240. Does not exist. 1.3's AAC player keeps the truncated frame duration, 102,400,000 / rate (0x18b568), at + 0x518 as 3.1.1 keeps + 0x2d0c. Its seek, 0x18b710 to 0x18b744 in 0x18b48c (the AAC decoder's vtable 0x66bec0), finds the frame in 64 bits with 1,024,000 (0x18b72c) and stores it at + 0x4e0, but gives the codec the requested time (0x84454) instead of turning the frame back into ms through the truncated duration. 3.1.1's cause of the drift is absent from that path |
| `ab_aac_seek_div1` | `0x351be8` | none | new | V code | 0240. Does not exist, as ab_aac_seek_ms1 |
| `ab_aac_seek_ms2` | `0x3514bc` | none | new | V code, effect not measured | 0240. Does not exist as such. 1.3's other use of the truncated duration is 0x18b3d4, which turns a byte offset into ms through a seek table at 0x14a057f8 (frames x duration / 100,000) or the bit rate; whether that drifts was not measured |
| `ab_aac_seek_div2` | `0x3514c4` | none | new | V code | 0240. As ab_aac_seek_ms2 |
| `ab_cache_read_fn` | `0x57adc` | `0x2038b0` | new | V | 0240. The track cache's read (magic 'trch', called through the word at 0x673174), with 0x57adc's logic. The file's position comes from 0x11b5a8(file), not from a field |
| `ab_cache_read_site` | `0x57b98` | `0x203a10` | new | V | 0240. ldr r0, [sp, #8], then bl 0x11b5a8: the position plus the r4 bytes asked against the file size in sb ([cache + 0x28]); r5 the segment at the position or 0, r7 the first segment, r6 the cache, the file at [sp + 8]. 3.1.1 keeps the size in r1 and the bytes in r6, so the stub must be rewritten |
| `ab_cache_disk` | `0x57bc0` | `0x203a40` | new | V | 0240. The disk path, as 0x57bc0 |
| `ab_cache_eof` | `0x57c94` | `0x203b30` | new | V | 0240. Unlock (0xb03ec), then return 5 at 0x203c28 where 3.1.1 returns -7 |
| `ab_cache_copy` | `0x57ba8` | `0x203a24` | new | V | 0240. The copy from the cache. At 0x203b3c it reads [r5 + 0xc] and [r5 + 4] with r5 unchecked, as 3.1.1's 0x57c7c does, so the last partial block's bug is in 1.3's code |

### Now Playing list fix and Up Next

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `np_position_fn` | `0x7205c` | `0x9e57c` | 5F | V | entry to position, same body as 0x7205c (5F: the play position of an item) |
| `np_find_id_fn` | `0x65394` | `0x9a690` | new | V | ID to entry, same body as 0x65394, the cache at + 0x184 (3.1.1: + 0x13c) |
| `np_build_order_fn` | `0x3a768` | `0x1120bc` | 5F | V | builds an order cache, same body as 0x3a768; caches at + 0x2fc + 4 x order (3.1.1: + 0x264), orders below 0x31 (3.1.1: 0x27), the root at + 0x28 (3.1.1: + 0x24); 5F calls it the cached track list of a slot |
| `apple_list_build_order` | `0x3a768` | `0x1120bc` | 5F | V | as above |
| `apple_list_resolve_order` | `0x9afbc` | `0xeae38` | new | V | matched body (ratio 0.71), called from 0x9c838 |
| `apple_list_valid` | `0xaa4f4` | `0xad56c` | new | V | matched body (ratio 0.83); every list function above calls it first |
| `apple_list_free_cache` | `0x53a4c` | `0x964ec` | new | V | matched body (ratio 0.67) |
| `apple_hold_add` | `0xb1cd4` | `0xadbb8` | 5F | V | (browser, row): 5F's Add to On-The-Go; a wrapper that gets the browse list from 0x9bb98 and tail-calls 0xcd494 (browser, row, list), which has 3.1.1's body: -0x29 when On-The-Go (+ 0xce0) is not valid, the 1,000-song limit, 0x2358fc to add |
| `site_hold_add` |  | `0xadbb8` | 5F | V | as hook_hold |
| `apple_append` | `0x47ea4` | `0x93504` | 5F | V | same opening as 0x47ea4; 5F: (item, track list, cursor, 0), links with 0xd6614 |
| `site_append` | `0x47ea4` | `0x93504` | 5F | V | apple_append's first instruction, push {r4-r8, lr} |
| `apple_add_row` | `0x472f0` | `0x92bbc` | 5F | V address, arguments inferred | 5F: 0x2358fc adds one row with it; the prologue differs from 0x472f0 (it asks 0x9bc6c for the library first), so the arguments need checking |
| `apple_add_all` | `0x48878` | `0x9388c` | 5F | V address, arguments inferred | 5F: 0x2358fc adds all rows with it; same caveat |
| `apple_count_all` | `0x4de7c` | none | new | V | 0240. Does not exist. Where 3.1.1's 0xb1d78 counts with 0x4de7c, 1.3's 0xcd494 counts one of two ways: the browse list's kept songs with 0xcc7a8(browser), which builds an array at browser + 0xc88 once and leaves its count at + 0xc90, or another list's count, the halfword at [list + 0x28] + 0x32 |
| `apple_play_order` | `0x79418` | `0xa00d0` | new | V | called where 3.1.1's 0xb1d34 calls 0x79418, before 0x2358fc |
| `apple_remove` | `0x515e0` | `0x95958` | new | V | matched body (ratio 0.93) |

### Chapters

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `apple_chapter_count` | `0x3d67c` | `0x90ce0` | new | V | 0240. Called by apple_audio_chapters 0xac2c0 where 3.1.1 calls 0x3d67c. The chapter object differs: flag + 0xc bit 0, the chapter list at + 0x20, loaded on first use by 0x115974 ('name'), its count at + 4. 0177 rejected the matcher's 0x90ce0 for that layout; the call sites settle its role |
| `apple_chapter_start` | `0x3d638` | `0x90c74` | new | V address, R index base | 0240. Called where 3.1.1 calls 0x3d638: (object, n) -> the word at list + 0xc + 8n, with 1 read as 0 as on 3.1.1. It refuses n at or past the count, so whether n counts from 0 or 1 needs a check |
| `apple_chapter_name` | `0x3d198` | `0x90968` | new | V | 0240. (object, ms, 'name', 0, 0x200, buf): 0xac38c makes the same call as 3.1.1's 0xa8198, the object at audio + 0x700 on both |
| `apple_play_row` | `0xa781c` | `0xabb98` | 5F | V address, R what it plays | 0240. (browser, row, flag): reads the browse list (0x9bb98), compares it with On-The-Go (+ 0xce0), builds the queue through the play queue 0x196418 (0x1960b0, 0x235a54) and returns 0xffff0000 on failure, as 0xa781c does. 5F: it starts the list at the row. Whether a flag gives 3.1.1's queue of the one row was not checked |
| `apple_play_seek` | `0xa9c14` | `0xacfe0` | new | V | 0240. The same wrapper: 0x10bb40, then 0xbb0f4, as 0xa9c14 calls 0xa9c34, then 0xe1fc4. 0x10bb40 has 0xa9c34's body: the item (0x10d204), the 'yplt' seek 0x10bee4, the byte + 0x2b7, the position at + 0x2778 capped by + 0x2998 |
| `apple_audio_chapters` | `0xa80ac` | `0xac2c0` | new | V | 0240. Same body as 0xa80ac: the literal 0x2994, the database object at audio + 0x2a8 (3.1.1: + 0x2ac), then 0x90ce0 |
| `apple_audio_chapter` | `0xa81a8` | `0xac3c0` | new | V | same shape as 0xa81a8: the audio object's + 0x2a8 (3.1.1: + 0x2ac), the flag 0x20000000 test |
| `site_np_counter` | `0x74f0c` | `0x1e8868` | 5F, new | V | 0240. Now Playing's string provider 0x1e804c, case 0x63c3 (5F): formats 'Str ' 0x63c5 with the queue position plus 1 and the count into provider + 0x40 (3.1.1: + 0x1480); then add r0, r5, #0x40 returns it, r5 the provider. The buffer's size was not measured |
| `site_np_elapsed` | `0x74e74` | `0x1e87cc` | new | V code, R meaning | 0240. The provider's case 0x63c0: 0x1ec044 gives two times and 0x1edbe0 formats the first with flag 0 into provider + 0x80; case 0x63c1 formats the second with flag 1. So 0x63c0 is the elapsed time and 0x63c1 the time left (I); r5 the provider |

### Core data and hardware the C code reads

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `BUTTONS` | `0x10419c6c` | `0x1081d9b8` | new | V address, bits inferred | the wheel interrupt 0x281350 (3.1.1: 0x149638) stores the held buttons at 0x1081d998 + 0x20 (3.1.1: 0x10419c50 + 0x1c), but shifts the status right by 26, not 27, so the button bits differ from 3.1.1's and must be re-measured |
| `wheel_irq` | `0x149638` | `0x281350` | new | V | same body as 0x149638 |
| `wheel_cmd` | `0x1556c4` | `0x283ea4 area` | new | V constant | the command 0x8000023a (ask for the held buttons) appears at 0x2813b8 and 0x283ea4, as in 3.1.1 |
| `GLOBAL_SCOPE` | `0x1041bab4` | `0x108c880c` | new | V | the lookup 0xd6220 reads the scope at [0x108c8788 + 0x84], as 0x949d0 reads [0x1041ba30 + 0x84] = 0x1041bab4 |
| `HEAP control` | `0x103ca084` | `0x10870154` | 5F | V address, R layout | the allocator 0x11ca20 reads the heap object through 0x1081da00, made at 0x10870154 by 0xc2e0c; 5F gives free bytes + 0, used + 4, allocations + 8 and up to 10 regions, where 3.1.1 has free + 4, used + 8, allocations + 0xc, region count + 0x10 and three regions |
| `ATA_DEVICE` | `0x1041fb90` | none | 5F, new | V layout, holder not found | 0240. The IDENTIFY parse 0x1433b4 copies the model, 40 bytes, to device + 0x13 and the firmware, 8 bytes, to + 0x3b, as on 3.1.1. The device object (0x64 bytes, vtable 0x66864c) is made in 0x2336dc and kept at the ATA controller's + 0x88 and + 0x28. No fixed word like 3.1.1's 0x1041fb90 was found, and the controller's holder was not traced |
| `cache_flush` | `0x6696c` | none | - | not needed | 0240. The core calls no Apple flush: hooks.S's core_sync_code commits and discards the cache itself and names 0x6696c in a comment only |
| `disk_power` | `0x10ef6c` | none | - | not needed | 0240. Named in core.c's comment on DEV_EN only; the core reads DEV_EN bit 25 itself |
| `cache_blocks` | `0x49d40` | none | - | not found | 0240. 1.3's read-ahead is the track cache ('trch', its read 0x2038b0), not 3.1.1's cache object at the parse driver's argument + 0xb64; where 1.3 keeps the number of blocks it got was not traced. Only the heap report reads it |

### Search on the 5G (0245)

Not a core entry: the Search extension in rainbos-extensions uses them. Read from `Firmware-13.6.3` and
`Firmware-25.6.3` with capstone and a scan of every `b` and `bl`, and run in rainbow-emu.

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `apple_search_shown` | none | `0x130b30` | 5F, new | V | the same bytes on both models. It calls 0x265164 through the thunk 0x9b310 and returns 0 when the hardware version's high half is 0xb and its low half below 0x11, else 1. Three callers, all through this gate: the Music menu's builder 0x130ca4 (call at 0x130cd0, the two Search rows through 0x1526ac), the main menu's item mask 0x105a04 (call at 0x105b2c, bit 0x10000000), and 0x1ea56c, a `b` to the gate whose address is the word at 0x4fcef8; 5F found the first two. The builder starts `SearchHelperThread` (0x155e7c) whatever the gate answers. In rainbow-emu stock 1.3 shows no Search row in Music on `--model video5g` (board 0xb0005) and shows it on `--model video` (0xb0011) |
| `apple_search_5g_no` | none | `0x130b50` | 5F | V | `movlo r0, #0`, word 0x33a00000, the gate's 5G answer; 0x130b54 `poplo {r4, pc}` returns it |

### Features built into the Video (0175): not looked for

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| `site_list_wheel` | `0x86700` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_list_event` | `0x8150c` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x23b704, the browse lists' event method (vtable 0x677290 + 0x30) |
| `apple_list_draw` | `0x5cdc4` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_list_to_top` | `0xab52c` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_view_invalidate` | `0x9107c` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x21ac04 marks a view's rectangle damaged |
| `apple_view_shown` | `0xe3ddc` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_wheel_click` | `0x625f4` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0xa69dc, the click of the lists |
| `apple_ms` | `0x6c218` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_timer_init` | `0x8bddc` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x13d7c8 (owner, timer, 0, 0) |
| `apple_timer_period` | `0xcdd84` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x151c24 (timer, ms), stops it first |
| `apple_timer_start` | `0xd2bd0` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x151694 |
| `apple_timer_stop` | `0xd3aa0` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x151c98 |
| `apple_gc_clip` | `0xc9c2c` | none | - | not looked for | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway |
| `apple_gc_new` | `0xf745c` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x211ac8 makes a 0x44-byte context, 0x211c04 frees it |
| `apple_gc_view` | `0x66efc` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x21a27c prepares a view's context, origin and clip |
| `apple_gc_colour` | `0xcac3c` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x2106e4 sets the colour, 4 bytes R, G, B, A (3.1.1 takes 0xrrggbb) |
| `apple_gc_fill` | `0xa4a38` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x211a00 fills a rectangle |
| `apple_gc_done` | `0x102318` | none | 5F | R (lead only) | Quick Scroll is built into the Video (0175); not looked for. Timers and drawing are general API, so a port needs them anyway; lead: 5F: 0x211c04 frees a context |
| `apple_text_width` | `0xd82a4` | none | 5F | R (lead only) | not looked for in this pass; lead: 5F: 0x2115a4 measures UTF-8 text (gc, text, width) |
| `apple_copybits` | `0xd6f6c` | none | 5F | R (lead only) | album art is built into the Video (0175); not looked for; lead: 5F: 0x1216a0, the blit core (source, target, source rect, target rect, colour, colour 2, mode, clip) |
| `site_np_string` | `0x7492c` | none | - | not looked for | album art is built into the Video (0175); not looked for |
| `site_view_draw` | `0x5cd58` | none | 5F | R (lead only) | album art is built into the Video (0175); not looked for; lead: 5F: 0x244924, the general label's draw method |
| `site_text_drawn` | `0x5bac0` | none | 5F | R (lead only) | album art is built into the Video (0175); not looked for; lead: 5F: 0x2438bc draws a label's text, called by the label draw 0x244924 |
| `site_marquee_stepped` | `0xc4370` | none | - | not looked for | long names scroll natively on the Video (0175); not looked for |
| `site_marquee_pause` | `0xd2ad4` | none | - | not looked for | long names scroll natively on the Video (0175); not looked for |
| `site_notes_title` | `0x72400` | none | - | not looked for | lyrics are built into the Video (0175), so the show-notes screen need not be reused; not looked for |
| `site_notes_length` | `0x722b0` | none | - | not looked for | lyrics are built into the Video (0175), so the show-notes screen need not be reused; not looked for |
| `site_notes_text` | `0x72358` | none | - | not looked for | lyrics are built into the Video (0175), so the show-notes screen need not be reused; not looked for |
| `site_music_tick` | `0xd1c58` | none | - | not looked for | lyrics are built into the Video (0175), so the show-notes screen need not be reused; not looked for |
| `apple_ring_empty` | `0x12c970` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `apple_engine_wait` | `0x129614` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `apple_ring_count` | `0x12354c` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `apple_request_position` | `0xdc944` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_request` | `0x89d80` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_tick` | `0x81050` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_prefs_save` | `0xa79e8` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_eof_drain` | `0x116eac` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_tx_mode` | `0x123f9c` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_command` | `0x116774` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_play_stop` | `0x116e30` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_output_mode` | `0x116000` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_ring_setup` | `0x14ceec` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_track_start` | `0x116480` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_track_started` | `0x11648c` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_other_decoder` | `0x115f60` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_wav_short` | `0x4f0d0` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_worker_dsp` | `0x15a8c4` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_worker_bytes` | `0x15a8cc` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_mp3_open` | `0xdb594` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_aac_open` | `0xdbe78` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |
| `site_gl_import` | `0xb693c` | none | - | not looked for | gapless playback is built into the Video (0175); not looked for |

### Layout, IDs and hardware

| Entry | 3.1.1 | Video 1.3 | Source | Mark | Notes |
| --- | --- | --- | --- | --- | --- |
| Core link base (`core.ld`, `build.py` `BASE`) | `0x356f20` | `0x7358c4` or the next aligned address | 0172 | V | Apple's code ends at `0x7358c4` |
| Core RAM limit (`core.ld` assert) | `0x390000` | `0x800000` | 0172 | V | Apple's statics start at `0x10800004` |
| Stock image length (`STOCK_IMAGE_LEN`) | `0x356f14` | `0x7358c4` of code; `osos` length `0x735a00` (5G) or `0x736000` (5.5G) | 0172 | V | the only per-build difference in the core's inputs |
| Extension string IDs (`FIRST_STRING_ID`) | `0x7a00` | `0x7a00` is free in the main block | new | V | 1.3's main `Str ` table (991 entries at `0x333308`) runs from -595 to `0x761d` and has nothing in `0x7a00` to `0x7aff`; the 24 language blocks were not checked. iPod5.5Firm adds its strings from `0x7e00` (R) |
| Extension function IDs (`FIRST_EXT_ID`, `LIST_FIRST_ID`) | `0x1000`, `0x1040` | above 5092 (`0x13e4`) | new, IE | V range start, R range end | 1.3's lookup table at `0x4fd740` gives `0x27`, `0x66`, `0x6a`, `0xf79`; ipod-enhanced checks that functions run from 3961 to 5009 and natives from 5010 to 5092 |
| Apple's script globals `G_CONTROLLER`, `G_LIST`, `G_BROWSE`, `F_DEFAULT_KEYS`, `F_PUSH`, `F_BACK` | `0x99d`, `0x99e`, `0x9ad`, `0x79e`, `0x74a`, `0x744` | not found | - | - | 1.3's TCmd `0x2380` is another program; its IDs for these must be read from it. 0240 read only the natives these globals hold: the controller is class `0x29` and the list class `0x2a` in both builds, with the member numbers in the rows above |
| Resource IDs `list.c` and `rainbos.h` use (`SETTINGS_MENU 0x278d`, `RAINBOS_STR_ON 0x27a1`, the screens table `0x2610` and on, title element `0x261f`, Now Playing `0x3320` to `0x3326`, show notes `0x3309`, `0x5001` to `0x5004`) | as listed | not mapped | 5F lead | R (lead only) | 1.3 numbers its resources differently. iPod5.5Firm gives the Settings menu as 24598 (`0x6016`), On and Off as `0x602e` and `0x602f`, the Artists screen as View 24486, its title as `Str` -30, and the song-change strings `0x63bd` to `0x63bf` and `0x63c3` |
| Key codes Menu and Select | `0x6e`, `0x6f` | `0x6e`, `0x6f` | 5F | R | iPod5.5Firm reads them from bits 16 to 23 of a key event; 1.3's events are typed 4 to 7 and `0xf`, not 3.1.1's phases, so `on_key`'s (phase, code) pairs need re-measuring |
| Key event FourCCs (`kDwn`, `kAut`, `kHld`, `kUp `) | all four in literals | `kDwn`, `kAut`, `kUp ` in literals; no `kHld` | new | V | relevant to the hold Menu binding below |
| Fast RAM: EQ block (`eq.c` `EQ_BLOCK`) | `0x40000f54` | `0x40000fe4` | 5F | V | the loader's literal; fields are bytes, see `hook_eq_precut` |
| Fast RAM: EQ work buffer (`EQ_WORK`) and fast EQ code (`IRAM_A`, `IRAM_B`) | `0x400010d8`, `0x40000434`, `0x400009cc` | `0x40001154`; stage and scaling `0x40000214` to `0x400003c8`; entry `0x40000ed0` to `0x40000fb8` | 5F, new | V | 0240: from the scatter table at `0x84058` and the EQ's literals; see eq_iram_a_img and eq_iram_b_img |
| Fast RAM: crash record (`crash.c` `FAST_RECORD`) and `IRAM_601C` | `0x40015200`, `0x4000601c` | not checked | 5F lead | R (lead only) | 1.3's start code copies a 0x90-byte struct from `0x40006000` (iPod5.5Firm `0x1658`), as 3.1.1's word at `0x4000601c` suggests; which fast RAM 1.3 leaves unused is not known |
| Processor ID `0x60000000` = `0x55` on the CPU | used by `crash.S` | the same test at `0x159cfc` | new | V | |
| Click wheel registers `0x7000c100` to `0x7000c140`, GPIO B, `USEC_TIMER 0x60005010`, `DEV_EN 0x6000600c` bit 25, `IIS_CONFIG 0x70002800`, `DEV_RS 0x60006004`, cache controller `0x6000c000`, `0xf000f044`, `0xf0004000` | as listed | the same | Rockbox, 5F | R | Rockbox's `pp5020.h` serves the PP5020 and the PP5022; iPod5.5Firm uses `USEC_TIMER`, `DEV_RS` and `DEV_EN` bit 25 on the 5.5G. The wheel interrupt reads `0x7000c000` and writes `+0x100`, `+0x104` (V) |
| Power source pins (`GPIOC_INPUT` bit 2, `GPIOD_INPUT` bit 3) | `0x6000d038`, `0x6000d03c` | GPIO L `0x6000d13c` bits 3 and 4 | 5F | R | iPod5.5Firm: bit 3 FireWire or charger, low for power; bit 4 USB, high for power |
| LCD bridge and backlight PWM (`crash.c`) | `0x70003000`, `0x7000a010` | no direct LCD | 5F, Rockbox | R | the Video's screen is a CPU framebuffer sent to the BCM2722 (iPod5.5Firm `0x164f44`); the crash screen needs a new draw path |

## Checks 0175 asks of the Video

0175's list for the address-map tickets: the shuffle bugs, the WAV decoder's early stop, the four audiobook limits,
the hidden `+0x93` shuffle mode, script 2120's binding, and the podcast show notes screen for Lyrics.

| Check | Answer on 1.3 | Mark |
| --- | --- | --- |
| Shuffle Bug 3, songs moving between albums | There: 0x946c8 to 0x946fc swaps with `work[j]` counted from the album's start, as 3.1.1's 0x4b884. 0242: in the hidden mode stock plays the four albums' songs mixed | V (0242 in rainbow-emu) |
| Shuffle Bug 2, a seed that stops the generator | There: 0xe5978 stores the seed from 0x55c unchecked as the state at `0x1081e048` and Park-Miller in 0xaf4b4 runs on it. 0242: with the seed forced to 0 the state stays `0x7fffffff` and Shuffle Songs plays in database order | V (0242 in rainbow-emu) |
| Shuffle Bugs 1 and 4, an index equal to n and the 16-bit cut | There in the code: 0xe59b0 and 0xe59bc cut n to 16 bits, and 0xaf4b4 scales the state through single precision (0x2a89e8). iPod5.5Firm patches 0xe59bc and 0xaf514 (R). Neither the 4G core nor the Video's fixes them | V for the code |
| WAV decoder stops a slot early | Absent (0242). Three 1-second WAV tones play in rainbow-emu as one run of 132,299 frames, all 3 x 44,100 but the zero sample each starts with; 3.1.1 loses 1,152 frames a track. The decoder itself was not identified (0240) | V in rainbow-emu |
| Audiobook limit: `mdhd` version 1 | There: 0x22bbf0 refuses any version but 0. 0242: stock goes back to the main menu on such a book | V (0242 in rainbow-emu) |
| Audiobook limit: 127 chapters | In the code of the chapter reader (0x22a738) and the track copy (0x278034), but not in effect (0242): the player's 128-entry copy does not exist, its getter 0x111348 answers a count of 0 (0240), and Next on a book with a 200-chapter QuickTime chapter track goes to the next book on stock | V (0242 in rainbow-emu) |
| Audiobook limit: chapter times at timescale 44,100 | In the code: 0x22a74c divides by `timescale / 1000` in integers. Not in effect, for the same reason (0242) | V |
| Audiobook limit: seek positions early by 0.043% | Absent from 1.3's seek: 0x18b710 to 0x18b744 finds the frame exactly and gives the codec the requested time, not the frame turned back through the truncated duration at + 0x518 (0240). The truncated duration still serves 0x18b3d4, a byte offset to ms. 0242: the 12 h 44.1 kHz mono book resumed at 11:40:00 shows 11:40:02 three seconds later, where 3.1.1 would show 18 s less | V (0242 in rainbow-emu) |
| The last partial cache block (0071 amended) | There: the track cache's read 0x2038b0 makes 3.1.1's choice at 0x203a10 and reads the segment at the position unchecked at 0x203b3c (0240); 1.3 returns 5 where 3.1.1 returns -7. 0242: resumed a minute before its end, stock stops the 12 h 22.05 kHz stereo book within 20 s and does not start the 4 h 44.1 kHz stereo book | V (0242 in rainbow-emu) |
| Hidden shuffle mode, settings `+0x93` | There: 0xb4120 loads `+0x93` and 0xb4128 passes it to the shuffle 0x94440 with `+0x92`, as 3.1.1 | V; 5F's Album Mix uses it (R) |
| Script 2120's binding of hold Menu | Does not apply: Hold Menu is built into the Video (0175), 1.3's TCmd is another program, and 1.3 has no `kHld` literal | V for the literal |
| Podcast show notes screen for Lyrics | Not needed: 1.3 shows lyrics itself (0175, V there). Not looked for | - |

0172 also asked about two code words that point into the slack after Apple's code: `+0x20450` (`0x107e2602`) and
`+0x6a778` (`0x107bab34`). Both are constants in arithmetic, loaded at `0x20110` and `0x6a474` and then multiplied
or added, in code that looks like obfuscation, not pointers. Nothing found here writes the slack. **V**

## Coverage

After 0240, for the 153 entries the Video needs:

| Group | Entries | Checked, 1.3 address | Checked, no counterpart in 1.3 | Not needed by the core | Unmatched | Of the checked, new in 0240 |
| --- | --- | --- | --- | --- | --- | --- |
| Core hook sites | 28 | 27 | 1 | 0 | 0 | 1 |
| Files, memory and resources | 13 | 12 | 1 | 0 | 0 | 3 |
| The script engine and the list natives | 16 | 15 | 0 | 0 | 1 | 8 |
| Music database and Album Artists | 16 | 16 | 0 | 0 | 0 | 1 |
| Shuffle fixes and Album Mix | 5 | 5 | 0 | 0 | 0 | 0 |
| EQ | 9 | 9 | 0 | 0 | 0 | 4 |
| WAV fix | 1 | 0 | 0 | 0 | 1 | 0 |
| Long audiobook fixes | 31 | 25 | 6 | 0 | 0 | 12 |
| Now Playing list fix and Up Next | 16 | 15 | 1 | 0 | 0 | 1 |
| Chapters | 9 | 9 | 0 | 0 | 0 | 8 |
| Core data and hardware the C code reads | 9 | 5 | 0 | 2 | 2 | 0 |
| **All the Video needs** | **153** | **138** | **9** | **2** | **4** | **38** |

Of 0240's 38, 5 confirm an iPod5.5Firm address that 0177 had on its word or as a lead (`dsp_chain`,
`apple_read_string_element`, `eq_iram_a_img`, `eq_iram_b_img`, `apple_play_row`) and 33 are new; two of those
followed an iPod5.5Firm lead to a different function (`apple_eq_preset_choose` from 0xace48, `site_np_counter` from
the provider 0x1e804c). 0240 also moved two checked hook sites, `hook_dsp_out` and `hook_unmount`, off 0177's
candidates. The 51 rows for features built into the Video are unchanged: 16 with a lead, 35 not looked for.

As 0177 left it, for all 204 rows:

| Group | Entries | V, address from prior art | V, new | R only | Lead only | Not found | Not looked for |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Core hook sites | 28 | 17 | 10 | 1 | 0 | 0 | 0 |
| Files, memory and resources | 13 | 5 | 5 | 0 | 0 | 3 | 0 |
| The script engine and the list natives | 16 | 3 | 4 | 0 | 0 | 8 | 1 |
| Music database and Album Artists | 16 | 14 | 1 | 1 | 0 | 0 | 0 |
| Shuffle fixes and Album Mix | 5 | 5 | 0 | 0 | 0 | 0 | 0 |
| EQ | 9 | 3 | 2 | 2 | 0 | 1 | 1 |
| WAV fix | 1 | 0 | 0 | 0 | 0 | 1 | 0 |
| Long audiobook fixes | 31 | 2 | 17 | 0 | 0 | 12 | 0 |
| Now Playing list fix and Up Next | 16 | 9 | 6 | 0 | 0 | 1 | 0 |
| Chapters | 9 | 0 | 1 | 0 | 1 | 7 | 0 |
| Core data and hardware the C code reads | 9 | 1 | 4 | 0 | 1 | 0 | 3 |
| Features built into the Video | 51 | 0 | 0 | 0 | 16 | 0 | 35 |
| **All** | **204** | **59** | **50** | **4** | **18** | **33** | **40** |

The table counts the rows of [the map](#the-map) above the layout table. "From prior art" means iPod5.5Firm or
ipod-enhanced named the same 1.3 address for the same role, and the row was then checked here. Leaving out the 51
rows for features the Video already has, the Video needed 153 entries: 109 checked (59 from prior art, 50 new), 4 on
iPod5.5Firm's word, 2 with a lead only, 33 not found and 5 not looked for.

## What 0240 found

- **The directory calls are an iterator.** `0x1e45d4` makes it in 0x44 bytes the caller gives, `0x1e42d4` returns
  each name in a string object, `0x1e4720` ends it. The core's extension scan has to use it instead of a handle.
- **The list natives exist, as virtual members.** All eight are in 1.3 with 3.1.1's signatures, at vtable slots of
  the controller (`0x66fe10`) and the list (`0x66cedc`). Their member numbers moved, which matters only to bytecode
  and to extensions that name members, such as Hold Menu's `0xcd`.
- **Two 3.1.1 bugs are gone and one is still there.** The player's 128-entry chapter copy does not exist (its getter
  answers 0 chapters), and the AAC seek no longer turns the frame back through the truncated duration, so neither
  fix has a site. The last partial cache block's unchecked read is in the track cache's read at `0x203b3c`.
- **Chapters work through a different chapter object.** Count, start and name are `0x90ce0`, `0x90c74` and
  `0x90968`, called from the audio object's chapter calls as on 3.1.1. Now Playing's counter and elapsed time come
  from the provider `0x1e804c`, cases `0x63c3` and `0x63c0`.
- **The two candidate hook sites moved.** The audio stages belong after the format step, at `0x24ac78`, as on 3.1.1.
  The unmount hook belongs at the loop's entry, `0xb03fc`, since `0xb0400` is the retry target.
- **What is left:** the WAV decoder, the list's row select, where 1.3 keeps the read-ahead's block count and the
  ATA device object's holder. None needs a player to find; the WAV decoder may be quickest in rainbow-emu (0239).

## What 0241 found

Ticket 0241 ported the core's safe start, heap report, loader, script functions, About row and crash screen to 1.3,
in this repository's `core/`, and ran them in rainbow-emu on both models. Read with objdump from `Firmware-13.6.3` and
checked in rainbow-emu (`--model video5g` and `--model video`). Marks as above.

- **The global lookup's hook moved** (V). 0177's site `0xd63d0` is reached two ways, and on the tag check's path
  (`0xd6238`) r0 is not an ID at all. The core hooks `0xd63c4`, `cmp r0, #6`, which only the search's end reaches,
  with r0 the untagged ID, r8 the slot and r4 the found flag's word holding 1. ID 6 is nil, found; the hook keeps
  that.
- **1.3's script ranges at run time** (V). The lookup's range words read in rainbow-emu after boot: natives from
  5010 (`0x10822abc`) to 5093 exclusive (`0x10822aa4`). RainbOS's function IDs start at `0x1400`, 5120, and the
  lookup reaches the core for them.
- **Opening a file to write keeps its old bytes** (V). Mode 2 creates a missing file, but a shorter write leaves the
  old file's tail. `0xcb8fc(path, volume)` deletes a file through the volume's vtable + `0x5c`, as `0xa4770` does
  for a Play Counts file of the wrong size; the core deletes a file before it writes it whole. `0xcd3ac(file, low,
  high)`, which reaches the volume's vtable + `0x88` through `0x225a94`, did not shorten a file in rainbow-emu; its
  role is not settled.
- **Folder names** (V). `0x1e42d4` gives each name alone, not a path: the 8.3 name in capitals when a file has no
  long name (`HELLO.RBX`), the long name otherwise (`crash-test.rbx`).
- **The held buttons** (V). `0x1081d9b8` reads `0x18` with Menu and Play held in rainbow-emu, so its bits are
  3.1.1's despite the wheel interrupt's shift by 26. The wheel's command `0x8000023a` answers on the Video as on
  the 4G, in rainbow-emu.
- **The heap object** (R for the fields, V for the address). `0x10870154`'s words at + 0, + 4 and + 8 read as free
  bytes, used bytes and allocations in rainbow-emu: free and used add up to 21,970,648 bytes at the boot and import
  samples and 21,964,864 at the 10 s tick, and the library's import moves bytes from one to the other.
- **The crash screen** (V in rainbow-emu, needs a player). The command interface at chip address `0xe0000` and
  `0x1f8`, which the boot loader and Rockbox draw through, shows the crash screen in rainbow-emu after 1.3 has
  started its own program on the BCM2722. Whether the chip still runs that command then, and where the backlight
  is driven from, need a player.
- **Not needed for this core:** the resource lookup, the hold-Select add, the unmount, the Artists count, the EQ
  loader and the audio stages, which serve API 1.1 and later or the fixes (0242).

## What 0242 found

Ticket 0242 ported the 4G core's fixes for Apple's bugs to 1.3, after checking each bug on stock 1.3 in rainbow-emu
(`--model video5g`), and records the ones 1.3 does not have. Marks as above; each test in `core/` boots stock 1.3 and
the core with the same steps.

- **In 1.3 and fixed** (V in rainbow-emu): shuffle Bugs 2 and 3, the version 1 `mdhd`, the last partial cache block,
  the EQ's clipping and the Now Playing list's copied caches. The fast EQ replaces Apple's fast-RAM EQ, which is
  3.1.1's instruction for instruction, with the block's lock, ready and stage flags in bytes at `0x40000fe4`, the 48
  kHz coefficients at + `0x6c`, the history at + `0xd0` and the rate at the queue's + `0x84`.
- **Not in 1.3** (V in rainbow-emu): the WAV decoder's early stop, the seek drift, and the chapter limits in effect.
  1.3's MP4 parser still caps its chapter table at 127 and divides by an integer timescale / 1000, but the player
  reads no chapters from it: Next on a book with a QuickTime chapter track goes to the next book. 1.3's chapter
  object (`0x90c74`, `0x90ce0`) loads its list from `'name'` atoms through 0x115974; that it reads the database's
  chapter data, which iTunes writes for the Video, is inferred, not checked.
- **1.3 resumes a book only when the database marks it** (V in rainbow-emu). 3.1.1 resumes from the bookmark at
  `mhit + 0x6c` alone; 1.3 also needs `mhit + 0xb1`, remember the position, set, as iTunes sets it for audiobooks.
  `research/0242-audiobooks/bookmark.py` sets it.
- **A book's position past 2^31 samples** (V in rainbow-emu, fixed by 0265). 1.3's AAC decoder seek, fast RAM
  `0x40008c08` (copied at boot from image `0x72e80c`; vtable `0x66bee4`), finds the frame as ms * rate / 1,024,000 in
  64 bits and stores it at + `0x24e0`, then passes (frame + 1) * 1024 as a 32-bit int to `0x4001dce0` (veneer
  `0x8445c`). That routine sign-extends the count into the player's 64-bit sample counter at + `0x2de8` under the lock
  at + `0x2df0` (`0x235df8`, `0x235dc0`), storing 0 for a negative count, and calls `0x4001dc0c`. The elapsed time
  comes from that counter: `0x4001dbb4` returns counter * 1000 / rate (+ `0x2e44`), which 0xf4eec stores at the
  player's + `0x2778` for Now Playing (`0x9bb30`) and, I, the bookmark. So on stock an AAC book resumed past 2^31
  samples (13:31:35 at 44.1 kHz, 27:03:11 at 22.05 kHz) plays from 0:00 (the 14 h book resumed at 13:40:00 shows
  0:00:02, and the 28 h 22.05 kHz book resumed at 27:40:00 shows 0:00:04), and with the version 1 fix a book past
  27:03:11 at 44.1 kHz plays from the position less 2^32 samples (the 28 h 44.1 kHz book resumed at 27:59:00 shows
  0:55:50). The MP4 sample index itself is right (track + `0x1bc` held frame 4,338,510 for 27:59:00). The fix
  replaces `0x40008c38` to `0x40008c44` with a jump to `ab_aac_seek_samples`, which stores the count in 64 bits. It
  covers the AAC decoder's seek alone. `0x4001dce0` has other callers, left as they are: `0x40019104` in fast RAM (a
  frame count times a frame size), and through its veneer `0x8445c`, 0x127cb8, 0x160ab8, 0x160ef0 and 0x1610e4.
  0x160ab8, 0x160ef0 and 0x1610e4 look like PCM paths, whose sample count stays below 2^31 for any file under 4 GiB
  (I). 0x127cb8 builds a 32-bit sample count that ends in `mvn r1, #0x210; add r1, r0, r1`, less 529, the MP3
  decoder's delay, and also calls the ms setter through 0x84454, so it is very likely the MP3 seek (I): an MP3 book
  resumed past 2^31 samples would then start its counter at 0 and play from 0:00, on stock and with the core. Not
  tested or fixed (new Video work is on hold). 3.1.1 resumes AAC books past 2^32 samples where they were.
- **The shuffle's state starts at 0** (V in rainbow-emu): `0x1081e048` reads 0 at 5 s, before the first shuffle,
  so the seed fix can mark the state seeded by itself, as on 3.1.1.
- **The wheel's rows** (V in rainbow-emu). Given one position at a time, 100 ms apart, 1.3 moves a list one row
  every four positions. In bursts of five, 10 ms apart, it moved one row a burst in some runs and more in others,
  so the tests that go far down a list turn one position at a time.

## What porting the core to the Video costs

An estimate in working days for one person who knows the 4G core, with the tooling used here or Ghidra. It feeds
[0181](https://github.com/rainbos-ipod/rainbos-tracker/blob/main/multi-model/0181-repos-sdk-and-catalog-for-several-models.md).
It is a range because the 33 unfound entries may be quick or may each lead into code 1.3 rewrote. 0240 has since done
most of the first table; see the note after it.

**Finish the map, about 9 to 13 days.**

| Work | Rows | Days |
| --- | --- | --- |
| Directory calls (open, read, close a directory) | 3 | 0.5 |
| The screen controller's natives, 1.3's script IDs for the six globals `list.c` uses, and the resource IDs of its screens table, read from 1.3's TCmd `0x2380` and resource tables | 8 natives, about 30 IDs | 2 to 3 |
| The WAV decode path, to settle whether the WAV fix applies | 1 | 1 |
| The rest of the audiobook fixes: the player's chapter table, the AAC seek, the cache read | 12 | 2 to 3 |
| Chapters: the chapter object, Next to a chapter, Now Playing's counter and elapsed time | 8 | 1 to 2 |
| The EQ block's layout, the fast-RAM EQ code's extent and copy, and whether the decoder step is the right place for audio stages | 5 | 1 to 2 |
| Free fast RAM for the crash record, the heap object's fields, the button bits, the ATA device | 5 | 1 |
| `count_all`, `eq_preset_choose`, `list_select` | 3 | 0.5 |

0240 did every row of this table but three parts: the WAV decode path, the script and resource IDs `list.c` uses,
and the row select, the ATA device's holder and the read-ahead's count. What is left of the map is about 3.5 to 5
days, so the port from here is about 17 to 27 working days, before emulator and player tests.

**Change the core beyond its addresses, about 13 to 22 days.**

| Work | Days |
| --- | --- |
| A symbol file and build parameters per model: `BASE`, the RAM limit, stock hashes, and `build.py`'s hook and fix tables per model, one for all three Video builds | 2 to 3 |
| Re-write the hook stubs for 1.3's registers and replaced instructions (lookup, resource, import, event, hold, unmount, audio stages) | 1 to 2 |
| Re-encode the fixes: the shuffle loop with r6, the chapter reader and track copy with 1.3's registers, the `mdhd` version 1 routine against 1.3's parser frame, the Now Playing list routines with 1.3's cache offsets | 2 to 3 |
| The file layer: object handles, volume 0, the directory calls | 1 |
| `list.c` on 1.3's screen classes, script IDs above 5092 and 1.3's resource IDs | 3 to 5 |
| `eq.c`'s block layout and the fast EQ | 1 to 2 |
| The crash screen through the framebuffer the BCM2722 shows, or a crash record without a screen | 2 to 5 |
| Heap report fields, safe-boot button bits | 0.5 to 1 |

**Test, not estimated.** RainbOS's tests run the 4G image in an emulator; nothing here says whether that emulator
runs 1.3 (iPod5.5Firm reports its own instrumented emulator runs 1.3, R). Bringing one up, then the player tests of
0190 and later, come on top.

**Total: about 22 to 35 working days, five to seven weeks**, before emulator and player tests. Each Video extension
that reads registers or offsets at a site (Album Artists, Album Mix, Up Next, Chapters, Custom EQ) then needs its
hook code checked for 1.3, about one to three days each. Gapless, Quick Scroll, Long Names, Album Art, Lyrics and
Hold Menu stay out on the Video (0175), so their 51 rows and their extension code cost nothing.

Two findings bear on 0181's SDK design beyond the cost:

- **One Video symbol file serves 5G, 5G Rev A and 5.5G**, since their `osos` code is byte-identical. The model
  split is two layouts for the installer (0172), not two cores.
- **A site name is not enough of a contract.** Many sites exist on both models with the same name and role but
  different registers, offsets or replaced instructions (`site_import_kind` has the kind in r5 and 32 cases;
  `site_shuffle_albums` loads `+0x93` second; `site_keep_artist`'s manager offsets moved). Extensions that read
  registers at a site would need per-model code, or the core would have to hand them values through the API.

## Open

- Four unmatched entries: `wav_bytes_left`, `apple_list_select`, `cache_blocks` and the holder of `ATA_DEVICE`.
  None needs a player to find.
- 1.3's script IDs for the six globals `list.c` uses and the resource IDs of its screens table (0177's layout table).
- Which core runs 1.3's decoder step 0x24ab48, and whether every codec's output passes 0x24ac78. Static work first;
  an emulator or a player settles it.
- Whether 1.3's event loop 0x151714 runs in several tasks as 3.1.1's does, which matters for the core's
  same-task check before file access.
- Whether `apple_chapter_start` counts from 0 or 1 on 1.3, whether `apple_play_row` can queue the one row, and
  whether the byte-offset conversion 0x18b3d4 drifts. The emulator settles all three.
- Where 1.3's chapters come from, and whether that path has a cap of its own (0242). A book whose database entry
  carries chapter data settles it in the emulator.
