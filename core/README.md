# The RainbOS Video core

The core is RainbOS 4G's core (rainbos-4g's `core/`), ported to Apple's RetailOS 1.3 on the iPod Video. It is
appended to Apple's `osos` at `0x736000`, past the end of either model's stock `osos`, and runs from hooks at six of
1.3's sites and its three exception vectors, and four more for the extension API. It also carries the 4G core's
fixes for those of Apple's bugs that 1.3 still has (ticket 0242), rewritten in place in Apple's code or branched to
the core. Every address is in [the address map](../docs/research/video-core-address-map.md).

| File | What it does |
|---|---|
| `build.py` | Compiles and links the core, checks each hook site's and fix's stock bytes, and writes `rainbos-core.json` for one model |
| `hooks.S` | The hook stubs, written for 1.3's registers and replaced instructions; the cache sync; the extensions' trampoline; the audiobook fixes' routines |
| `core.c` | Safe start, the heap report, the load log, the extension loader and API 1.0's entries, About's version |
| `strings.c` | API 1.1 and 1.2: registered strings and value strings, menu items and Settings items, answered at the resource lookup |
| `audio.c` | API 1.6: the extensions' audio stages, run on each output slot |
| `list.c`, `options.S` | API 1.3 and 1.8: extension lists on Apple's browse screens, and Options on a held Select ([the findings](../docs/research/video-lists.md)) |
| `memory.c` | API 1.4: heap counted against the extension that asked |
| `resources.c` | API 1.5: resources an extension replaces, answered after `strings.c`'s |
| `unmount.c`, `unmount.S` | API 1.7: the extensions' unmount functions, before disk mode unmounts the data volume |
| `api_stubs.c` | A weak stand-in for each API entry the core does not provide yet, which answers as a full table does |
| `eq.c`, `eqfast.S` | The EQ pre-cut and the fast EQ |
| `now_playing.c` | The Now Playing list fix |
| `crash.c`, `crash.S`, `crashfont.inc` | The crash screen, drawn through the BCM2722, the crash report and the skip marks |
| `files.h` | 1.3's file layer as the core uses it |
| `core.ld` | The link: the core at `0x736000`, its RAM below Apple's statics at `0x800000` |
| `paths.py` | Where the builds and tests find rainbos-tools, Apple's files, rainbow-emu and testlib |
| `test_e2e.py`, `test_crash.py`, `test_release.py`, `test_lists.py` | The platform's tests; the repository's README says how to run them |
| `test_shuffle.py`, `test_audiobooks.py`, `test_eq.py`, `test_now_playing_list.py` | The fixes' tests, each against stock 1.3 |

## Hooks

| Site | Instruction | Stub | When |
|---|---|---|---|
| `0xb4a68` | `mov r4, r0` | `hook_boot` | the database load, once the data volume is mounted: safe start, the crash record, the loader, the first report |
| `0xafd1c` | `add r0, sp, #0x60` | `hook_import` | the iTunesDB import's end: a heap sample |
| `0x151738` | `ldr r5, [r4, #0x20]` | `hook_event` | every event of the interface task: the samples and writes every 10 s, the COP's crash |
| `0xd63c4` | `cmp r0, #6` | `hook_lookup` | the script engine's global lookup has found nothing: the extensions' functions |
| `0x9eeac` | `mov r2, #0xff` | `hook_about_version` | About's version text: "RainbOS X.Y", or "RainbOS safe" |
| `0x21f2a4` | `ldr r0, [sp]` | `hook_resource` | the resource chain lookup's exit: extensions' strings and edited menus (API 1.1, 1.2) |
| `0x24ac78` | `mov r6, r0` | `hook_audio` | the decoder step's slot is final 16-bit stereo, after Apple's EQ: the audio stages (API 1.6) |
| `0xb03fc` | `push {r4, lr}` | `hook_unmount` | disk mode's unmount loop, once, before it waits for open files: the extensions' unmount functions (API 1.7) |
| `0xadbb8` | `push {r4, lr}` | `hook_hold` | Apple's add to On-The-Go on a held Select: Options, when an extension's option applies (API 1.8) |
| `0x23ff74` | `mov r0, #1` | `hook_eq_precut` | Apple's EQ loader has filled the EQ block: the pre-cut |
| `0x4`, `0xc`, `0x10` | `b` to Apple's handlers | `crash_undef`, `crash_prefetch`, `crash_data` | the crash screen |

## What differs from the 4G's core

- **Files are objects.** `apple_open(volume, path, mode, block bytes)` returns a C++ file object or a small negative
  error; the data volume is 0. Opening a file to write keeps its old bytes past what is written, so the core deletes
  a file with `apple_remove` before it writes it whole.
- **Folders are listed with an iterator** that gives each name as a string object; the loader copies the names out
  before it opens any file.
- **Script IDs start at `0x1400`,** 5120, above 1.3's last, 5092.
- **The crash screen** draws a 320 by 240 frame through the BCM2722's command interface, each glyph pixel 2 by 2, and
  keeps the crash record in SDRAM alone, since which fast RAM 1.3 leaves alone is not known.
- **The API grows by entry.** `rainbos.h` holds every entry through API 1.8 in the 4G mono's order, and
  `RAINBOS_API_MINOR` is the highest version whose entries are all here. Strings, menu items and Settings items
  (1.1, 1.2) and audio stages (1.6) are in `strings.c` and `audio.c`; lists and Options (1.3, 1.8) in `list.c`,
  counted memory (1.4) in `memory.c`, replaced resources (1.5) in `resources.c` and unmount functions (1.7) in
  `unmount.c`. 1.3 has no function that sets a list's highlight, so `list.c` sets it through the highlight object
  and redraws the view itself. Extensions name a model they are built for in
  `extension.json`'s `models`.
- **Menus.** A 1.3 Menu item is ten words like 3.1.1's, but its position code and label sit in word 6 and the value
  ID a Settings item shows in the low half of word 7, where 3.1.1 has them in words 5 and 6. Settings is Menu
  `0x6016`; its position codes start at `0x308`. Strings registered by extensions take IDs from `0x7a00`, a block
  1.3's resources do not use.
- **What an extension written for the 4G mono finds.** For extensions only (not with `RAINBOS_CORE`), `rainbos.h`
  turns `apple_current_volume` and `apple_open` into calls with 3.1.1's shape over 1.3's file objects, opening a file
  to write after deleting it, as 3.1.1's open truncates; it defines `RAINBOS_EXTERNAL_POWER()` for the GPIO L pins,
  `RAINBOS_STR_ON` and `RAINBOS_STR_OFF`, the `RAINBOS_SETTING_` value IDs and the arrow's value ID.
- **Not ported yet:** the heap report's free-list walk, disk kind and read-ahead count.

## The fixes

The 4G core's fixes for Apple's bugs, each checked on 1.3 in rainbow-emu before it was ported (ticket 0242). Each
test boots stock 1.3 and the core on the 5G with the same steps; the fixes' bytes are the same on the 5.5G.

| Fix | On 1.3 | Where | Test |
|---|---|---|---|
| Shuffle Bug 3: the album shuffle's inner loop swaps with a song counted from the list's start, not the album's, in the hidden mode that shuffles songs inside albums | There: stock moves songs between albums | `SHUFFLE_FIXES`, 14 words at `0x946c8` | `test_shuffle.py` |
| Shuffle Bug 2: a seed of 0, `0x7fffffff` or `0x80000001` stops the generator, and every index is one past the end | There: with the seed forced to 0 the state stays `0x7fffffff` and Shuffle Songs plays in database order | `SHUFFLE_FIXES`, 8 words at `0xe5984`; the state at `0x1081e048` marks itself seeded and the seed becomes 1 to `0x40000000` | `test_shuffle.py` |
| A version 1 `mdhd`, which a book past 2^32 samples needs | There: stock goes back to the main menu | `AUDIOBOOK_FIXES`, the branch at `0x22bbf0` to `ab_mdhd_version` | `test_audiobooks.py` |
| An AAC book's position past 2^31 samples (ticket 0265): the AAC decoder's seek hands the player's sample counter (frame + 1) * 1024 as a 32-bit int, which `0x4001dce0` sign-extends and stores as 0 when negative | There: the 14 h 44.1 kHz book resumed at 13:40:00 plays from 0:00:02; with the version 1 fix, the 28 h 44.1 kHz book resumed at 27:59:00 plays from 0:55:50, the position less 2^32 samples | `AUDIOBOOK_FIXES`, 4 words at image `0x72e83c` (fast RAM `0x40008c38`) that jump to `ab_aac_seek_samples`, which stores the count in 64 bits. The likely MP3 seek, 0x127cb8, has the same 32-bit count and is not fixed (unconfirmed) | `test_audiobooks.py` |
| The last partial block of a book: a read that reaches the end of the file is copied from the track cache whether it holds it or not | There: resumed a minute before its end, stock stops one book early and does not start another | `AUDIOBOOK_FIXES`, the branch at `0x203a10` to `ab_cache_read` | `test_audiobooks.py` |
| EQ pre-cut: a preset that boosts clips loud music | There: R & B clips 110,094 samples of 4 s of a 100 Hz tone at -6 dBFS; the core lowers it by 7.5 dB and clips none | `hook_eq_precut` and `eq.c` | `test_eq.py` |
| Fast EQ: the same samples as Apple's EQ for fewer instructions | Apple's EQ is 3.1.1's, instruction for instruction, so the 4G's passes fit; the instruction count was measured on the 4G only | the veneer's word at `0x845b0` and the fast-RAM code at `0x7163b0` and `0x71706c`, `eq.c` and `eqfast.S` | `test_eq.py`, bit for bit against Apple's EQ |
| Now Playing list: two of the playing list's five order caches copy a third | There: Shuffle Songs on 5,000 tracks takes 112.3 bytes a track on stock, 92.3 with the core | `NOW_PLAYING_FIXES`, branches at `0x9e57c`, `0x9a690` and `0x1120bc` to `now_playing.c` | `test_now_playing_list.py` |

Four of the 4G's fixes have nothing to fix on 1.3, and the core leaves them out:

- **WAV tracks lose their last 1,152 frames** on 3.1.1. On 1.3 three 1-second WAV tones play as 132,299 frames, all
  of them.
- **Seek positions 0.043% early.** 1.3's AAC seek gives the codec the time asked for; a book resumed at 11:40:00
  shows 11:40:02 to 11:40:04 three seconds later, where 3.1.1 shows 18 s less.
- **Chapter times at timescale 44,100 and the 127-chapter cap.** The MP4 parser's chapter reader `0x22a680` still
  has both, but 1.3's player reads no chapters from the table it fills: the player's getter `0x111348` answers 0
  chapters, and Next on a book with a 200-chapter QuickTime chapter track goes to the next book on stock.
- **The player's 128-entry chapter copy** does not exist in 1.3.

Shuffle Bugs 1 and 4, an index equal to n from the generator's single-precision scaling and the 16-bit cut of n at
`0xe59b0`, are in 1.3 as in 3.1.1; neither core fixes them. One limit is 1.3's own and not fixed: with the core, a
book with a version 1 `mdhd` opens, but resumed past 2^32 samples, 27:03:11 at 44.1 kHz, it starts at the position
less 2^32 samples (the 28 h book resumed at 27:59:00 plays from 0:55:50).

## Needs a player

Whether the BCM2722 runs the command interface after 1.3 has started its program, where the backlight is driven
from, the click wheel's reply to the core's button query, the power pins on GPIO L, and the heap object's fields
(marked R in the address map) are all checked in rainbow-emu only.
