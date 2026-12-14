# The RainbOS Video core

The core is RainbOS 4G's core (rainbos-4g's `core/`), ported to Apple's RetailOS 1.3 on the iPod Video. It is
appended to Apple's `osos` at `0x736000`, past the end of either model's stock `osos`, and runs from hooks at five of
1.3's sites and its three exception vectors, and four more for the extension API. Every address is in [the address map](../docs/research/video-core-address-map.md).

| File | What it does |
|---|---|
| `build.py` | Compiles and links the core, checks each hook site's stock instruction, and writes `rainbos-core.json` for one model |
| `hooks.S` | The hook stubs, written for 1.3's registers and replaced instructions; the cache sync; the extensions' trampoline |
| `core.c` | Safe start, the heap report, the load log, the extension loader and API 1.0, About's version |
| `strings.c` | API 1.1 and 1.2: registered strings and value strings, menu items and Settings items, answered at the resource lookup |
| `audio.c` | API 1.6: the extensions' audio stages, run on each output slot |
| `list.c`, `options.S` | API 1.3 and 1.8: extension lists on Apple's browse screens, and Options on a held Select ([the findings](../docs/research/video-lists.md)) |
| `memory.c` | API 1.4: heap counted against the extension that asked |
| `resources.c` | API 1.5: resources an extension replaces, answered after `strings.c`'s |
| `unmount.c`, `unmount.S` | API 1.7: the extensions' unmount functions, before disk mode unmounts the data volume |
| `api_stubs.c` | A weak stand-in for each API entry the core does not provide yet, which answers as a full table does |
| `crash.c`, `crash.S`, `crashfont.inc` | The crash screen, drawn through the BCM2722, the crash report and the skip marks |
| `files.h` | 1.3's file layer as the core uses it |
| `core.ld` | The link: the core at `0x736000`, its RAM below Apple's statics at `0x800000` |
| `paths.py` | Where the builds and tests find rainbos-tools, Apple's files, rainbow-emu and testlib |
| `test_e2e.py`, `test_crash.py`, `test_release.py` | The tests; the repository's README says how to run them |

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
- **Not ported yet:** the 4G core's fixes (shuffle, EQ, WAV, long audiobooks, the Now Playing list) and the heap
  report's free-list walk, disk kind and read-ahead count.

## Needs a player

Whether the BCM2722 runs the command interface after 1.3 has started its program, where the backlight is driven
from, the click wheel's reply to the core's button query, the power pins on GPIO L, and the heap object's fields
(marked R in the address map) are all checked in rainbow-emu only.
