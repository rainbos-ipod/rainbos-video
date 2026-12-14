# Research: Apple's list screens on the Video, and lists from extensions

> **Findings only.** Measured on 2026-12-14 for ticket 0244 by reading 1.3's `TCmd` program and code in
> `Firmware-25.6.3`'s `osos` (the 5G's is the same up to `0x7358c4`), and by running `Firmware-13.6.3` in
> rainbow-emu (`--model video5g`) with its GDB server on testlib's 100-track disk. Marks: **V** checked in the image
> or in a run, **I** inferred. The 3.1.1 findings this follows are rainbos-4g's `docs/research/apple-list-screens.md`
> and `nested-lists.md`. ipod-enhanced's 5.5G notes (MIT) gave the `TCmd` layout and the script globals table.

## Answer

1.3 keeps 3.1.1's design: a list screen asks a commander, the browse object, for its row count (`'VMax'`) and each
row's text (`'Str '` with a row index), Artists' action sets the next title and the count and an on-enter handler,
and the on-enter handler binds the keys and pushes the screen. Every ID and offset moved. With them the 4G core's
`list.c` ports with one change: 1.3 has no function with 3.1.1's `apple_list_select`, so the core sets the highlight
with the list's highlight object and redraws the view itself. The core's `list.c` opens lists, nested lists and
Options this way, and an extension's list redraws a row, closes, and comes back on Menu with its highlight (V).

## The program

`TCmd` `0x2380` holds 1,064 functions with IDs 3961 to 5009 (a few explicit IDs below), each a five-halfword header
and bytecode with 3.1.1's opcodes; the opcode table at `0x6bc140` is byte for byte 3.1.1's at `0x331c44` (V). The
Music menu is `Menu` `0x5f78`; its items' actions are tagged function IDs, Artists' `4200` (V).

| 3.1.1 | 1.3 | What | Mark |
| --- | --- | --- | --- |
| `G[0x99d]` | `G[5010]` | the screen controller, class vtable `0x66a510` | V |
| `G[0x99e]` | `G[5011]` | the list, vtable `0x66fa6c` | V |
| `G[0x9ad]` | `G[5028]` | the browse object, commander `0x6380`, vtable `0x670f54` | V |
| `0x76b` | `4020` | sets the next title: `4018` saves element `0x5fbc`, `4019` sets it with provider and string | V |
| `0x74a` | `3981` | pushes a screen: `G[5011]` member `0xb6` with the pending globals 5012 to 5015 | V |
| `0x744` | `3973` | Menu: back a level | V |
| `0x79e` | `4073` | binds Play's default keys when a screen is pushed over | V |
| `0x261f` | `0x5fbc` | the title element | V |
| `0x261d` | `0x5fba` | the header view the list item passes to member `0x9d` | V |
| `0x75d`, `0x75f` | `4005`, `4007` | keep the Menu and click handlers in globals 5016 and 5017 and bind (3, 0x6e) and (3, 0x6f) to them | V |

Artists' action `4200` calls browse members `0x108`, `0x129` (when it answers true, the list has one artist and
`4200` opens that artist's songs at once), sets the title `(0x80, Str -30)` and calls `4201`: save (3, 0x10)
(member `0x7e`), the count (member `0x125`, `0x1e97bc`), on-enter `4202` (member `0x88`) and on-return `4073`
(member `0x8c`). `4202` binds Play (3, 0x10), Menu through `4005(3973)`, the click through `4007(4203)` and the hold
(2, 0x6f) to `4204`, then the header and `3981(0x5fa6)` (V).

## The browse screens

Each screen names a model view of kind `0x1700` whose words at + 0x10 and + 0x14 are the count's value ID and the
commander, and a row template one ID below whose `'Str '` is the rows' string ID (V, from the `View` resources).
The count fields are those the browse object's value method `0x1e804c` (vtable + 0x5c) reads for `'VMax'` (V, the
getters `0x254bxx`; Artists' and Albums' also seen change in a run).

| Screen | View | `'VMax'` | Count at browse + | Rows `'Str '` | Apple's on-enter |
| --- | --- | --- | --- | --- | --- |
| Artists | `0x5fa6` | `0x6385` | `0xcc` | `0x6423` | `4202` |
| Albums | `0x5fa4` | `0x6382` | `0xc4` | `0x6421` | `4184` |
| Genres | `0x5fa8` | `0x6386` | `0xd0` | `0x6424` | `4208` |
| Playlists | `0x5fa1` | `0x6387` | `0xd4` | `0x6425` | `4141` |
| Composers | `0x5fa7` | `0x6384` | `0xc8` | `0x6422` | `4174` |

1.3's vtables hold pointers, not 3.1.1's offsets from the vtable. The browse object's row method is `0x1ec614` at
vtable + 0x74 (`0x670fc8`; 3.1.1's + 0x68), called `(this, type, id, row, &out)`; it answers a pointer to UTF-8 text
(V: the text sat at browse + 0xe0). Its "value changed" method is vtable + 0x54 (`0x21f37c`; 3.1.1's + 0x48),
which `0x1e97bc` calls with `'VMax'` and the ID (V).

## Levels and the list

- The controller's navigation object is at controller + 0xe0 (vtable `0x6670b4`); its + 4 is the current level, a
  record (vtable `0x66dbf0`) whose + 0x10 is the level under it and + 0x24 the tagged on-enter handler, + 0x2c the
  on-return one (V: Music's level holds `4158` and Artists' `4202` and points at Music's). `apple_on_enter` and
  `apple_on_return` hand their handler to that object's vtable + 0x48 and + 0x5c.
- Menu runs the bound (3, 0x6e) handler, and Apple's back runs the on-enter handler of the level under, as on 3.1.1
  (V: the core's handlers ran on each Menu, and on coming back to a list).
- The list's current screen is at list + 0x24, its ID the low half of + 0x1c (V: `0x5fa6` on Artists). The list
  view is at list + 0x28; `apple_view_find` with kind `0x1700` answers that view itself (V).
- `apple_list_row` (`0x19ec7c`) reads the row from the view's highlight object at view + 0xa8 (vtable `0x66b4dc`),
  whose + 0x138 answers the row at highlight + 0xa4 (V).

## Setting the highlight

0240 found no function with 3.1.1's `apple_list_select` shape. The highlight object's vtable + 0x12c (`0x17f3b0`)
clamps a row to the view's bounds at view + 0xb4 and + 0xb8, stores it at + 0xa4 and sets the flag at + 0xa8 (V,
code). Calling it with row 5 and then `0x21ac04` on the view (5F: marks a view for redrawing) redrew Artists with row
5 highlighted, and `apple_list_row` then read 5 (V). The core's `select_row` does exactly that.

## Options

Holding Select on a row runs `4204`, which reaches `0x1eb5a4`, which calls Apple's add to On-The-Go `0xadbb8`
(browser, row) and flashes the row when it returns 0 (V, code). The core's hook at `0xadbb8` opens Options and
returns `-0x29`, what `0xcd494` returns when On-The-Go is not valid, so the row does not flash (V in a run: Options
opened over Albums, its option opened a list over it, and Menu came back to Options and then to Albums with its
highlight).

## The run

A test extension added "List Test" to Music after Audiobooks, a six-row list whose last row opened a two-row list and
whose other rows toggled a mark with `redraw_row`, and an option that opened the two-row list. In rainbow-emu on the
5G: the list opened with its title; a chosen row redrew with its mark and the highlight stayed; the inner list
opened and its choice closed it with `close_list`, back to the outer list; Menu went back to Music and the outer
list's `closed` ran; Options opened on a held row, its option opened the inner list, and Menu came back to Options
and then to Albums. The same extension's `on_unmount` ran when USB was plugged in, and its `replace_resource` of
`'Str '` `0x5f7e` made the main menu's first row read "Musik" (V).

## For Up Next, Chapters and Album Artists

These three extensions reach into 3.1.1's music manager, play queue and track records beyond the API, so they need
their own Video code; what one run on the 5G showed, after playing Songs' third row and going back to Songs:

- Options' first argument, the one 0xadbb8 takes, is the browse object's + 0x1c (V: `0x11e27a88`, the object
  `apple_artists_count` passes on too), not 3.1.1's music manager.
- The play list object is `[0x1081d9cc]` (vtable `0x66cad4`, as iPod5.5Firm's notes give): + 4 its track list, + 8
  the same object as Options' first argument, + 0x14 the playing position (V: 2).
- The track list's root is at + 0x28; the root's + 0x20 is its first entry, + 0x24 its last and the halfword at
  + 0x32 the count (V: 40). An entry holds the list at + 0, the root at + 4, the next and previous entries at + 8 and
  + 0xc and the track record at + 0x20 (V); iPod5.5Firm's notes give the shuffle position at + 0x24 (R).
- Found by ticket 0260 (V in rainbow-emu; the addresses and their notes are in `sdk/apple.ld`): the player is the
  word `0x1081d9cc`, a play list editor whose + 4 is the queue and + 0x14 the playing position, and
  `0x235a54(player, position)` gives the playing entry; its vtable + 0x10, `0x19602c`, adds a row or all rows to the
  queue through `0x92bbc` and `0x9388c`, as `0xcd494` adds to On-The-Go, and each copy goes through `0x93504`, 3.1.1's
  `0x47ea4`. A track record's title is the title pool's (+ 0xb4) index at + 0x28 and its artist the artists' pool's
  (+ 0xe0) at + 0x2c. The Artists table is the browser's + 0xc48 and + 0xc50. A track's chapter object is
  [track + 0x10] + 0x14, and Now Playing's counter is formatted into the browse object's + 0x40 at `0x1e8868`.

## Open

- Turning the wheel moves a row about every four positions after a first four on each screen in rainbow-emu, and a
  turn sometimes moves one row more; tests check the highlighted row on screenshots.
- On the Video the clicker plays through the I2S output, so after a click the core finds the output on and the disk
  off and defers its log writes as it does during playback (core.c's `write_would_wake_disk_in_playback`). Whether
  1.3 turns the I2S output off between clicks on a player is not known.
