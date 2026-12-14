# The RainbOS Video core

The core is RainbOS 4G's core (rainbos-4g's `core/`), ported to Apple's RetailOS 1.3 on the iPod Video. It is
appended to Apple's `osos` at `0x736000`, past the end of either model's stock `osos`, and runs from hooks at five of
1.3's sites and its three exception vectors. Every address is in [the address map](../docs/research/video-core-address-map.md).

| File | What it does |
|---|---|
| `build.py` | Compiles and links the core, checks each hook site's stock instruction, and writes `rainbos-core.json` for one model |
| `hooks.S` | The hook stubs, written for 1.3's registers and replaced instructions; the cache sync; the extensions' trampoline |
| `core.c` | Safe start, the heap report, the load log, the extension loader and API 1.0, About's version |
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
- **API 1.0.** The extension API is the log, script functions and word patches. Strings, menu items, lists, counted
  memory, resources, audio stages, unmount and Options come as the Video's core gains them. Extensions name a model
  they are built for in `extension.json`'s `models`.
- **Not ported yet:** the 4G core's fixes (shuffle, EQ, WAV, long audiobooks, the Now Playing list) and the heap
  report's free-list walk, disk kind and read-ahead count.

## Needs a player

Whether the BCM2722 runs the command interface after 1.3 has started its program, where the backlight is driven
from, the click wheel's reply to the core's button query, the power pins on GPIO L, and the heap object's fields
(marked R in the address map) are all checked in rainbow-emu only.
