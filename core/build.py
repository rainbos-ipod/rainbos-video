#!/usr/bin/env python3
"""Builds the RainbOS Video core into a patch file for the installer.

    python3 core/build.py [--stock Firmware-13.6.3 | --model ipod-video-5g] [--version 0.1] [--out build/core]

Compiles every .c and .S file in core/ for the ARM7TDMI in ARM state with Apple's clang, links them at 0x736000
with ld.lld against the symbol file sdk/apple.ld, refuses any instruction the ARM7TDMI cannot run, and writes
`rainbos-core.json`: the linked core appended to osos, and a `bl` or `b` into it at each hook site. Each hook site's
write carries the SHA-256 of the stock instruction it replaces, which the installer checks before writing. It also
rewrites two shuffle bugs and two long audiobook limits in place, branches over three of Apple's list functions to
trim the Now Playing list's order caches, and replaces Apple's fast-RAM EQ with the core's (ticket 0242), each write
carrying the SHA-256 of the stock bytes it replaces.

One core serves both Video models: the 5G's Firmware-13.6.3 (the same file as Firmware-20.6.3) and the 5.5G's
Firmware-25.6.3 hold the same osos bytes up to the end of Apple's code, so every write is the same on both. The core
starts at 0x736000, past the end of either stock osos. The patch names the model's stock file by its SHA-256, so it is
built for one model at a time: the one whose file --stock is, or else --model (default ipod-video-5g). The two models'
patches differ in that hash alone. With --stock, the build also checks the hook sites and the fixes against the stock
binary.

The About screen's Version row reads "RainbOS <version>" in place of Apple's 1.3. rainbos-tools' release.py passes
the release's version with --version; a developer build without it reads "RainbOS dev".
"""

import argparse
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import MODEL_5G, MODELS, REPO, SDK  # noqa: E402, puts rainbos-tools on sys.path
from models import model  # noqa: E402
from toolchain import CFLAGS, check_instructions, run, symbols  # noqa: E402

BASE = 0x736000
# Apple's statics start at 0x10800004 (1.3's scatter-load table at 0x84064), so the core and its RAM end below.
RAM_LIMIT = 0x800000

# Each hook site: image offset, the stock instruction there, the stub, and how the site enters it. A `bl` stub
# runs the instruction it replaces and returns after the site; a `b` stub replaces the path from the site on. Every
# site is the same on the 5G and the 5.5G (docs/research/video-core-address-map.md).
HOOKS = [
    (0x0B4A68, 0xE1A04000, "hook_boot", "bl"),    # mov r4, r0: the database load, after its push
    (0x0AFD1C, 0xE28D0060, "hook_import", "bl"),  # add r0, sp, #0x60: the importer's normal exit
    (0x151738, 0xE5945020, "hook_event", "bl"),   # ldr r5, [r4, #0x20]: the event loop, after its receive
    (0x0D63C4, 0xE3500006, "hook_lookup", "b"),   # cmp r0, #6: the global lookup has found nothing
    (0x09EEAC, 0xE3A020FF, "hook_about_version", "bl"),  # mov r2, #0xff: About's version text has been formatted
    (0x0B03FC, 0xE92D4010, "hook_unmount", "b"),  # push {r4, lr}: disk mode's unmount loop, once (unmount.S)
    (0x0ADBB8, 0xE92D4010, "hook_hold", "b"),  # push {r4, lr}: Apple's add to On-The-Go, held Select (options.S)
    (0x21F2A4, 0xE59D0000, "hook_resource", "bl"),  # ldr r0, [sp]: the resource chain lookup's exit (API 1.1)
    (0x24AC78, 0xE1A06000, "hook_audio", "bl"),  # mov r6, r0: the decoder step's slot is final (API 1.6)
    (0x23FF74, 0xE3A00001, "hook_eq_precut", "bl"),  # mov r0, #1: the EQ loader, before it marks the block ready
    # Apple's exception vectors, on both cores (crash.S): each `b` to Apple's handler, which calls 0x90494 with the
    # kind, becomes a `b` to the crash screen's entry.
    (0x000004, 0xEA000067, "crash_undef", "b"),     # b 0x1a8: undefined instruction
    (0x00000C, 0xEA00006B, "crash_prefetch", "b"),  # b 0x1c0: prefetch abort
    (0x000010, 0xEA000070, "crash_data", "b"),      # b 0x1d8: data abort
]
DEV_VERSION = "dev"
VERSION_RE = re.compile(r"[0-9A-Za-z.\-]{1,4}")


# --- Shuffle fixes (ticket 0242; the 4G's are ticket 0083) ---
# Two of the shuffle bugs that iPodFirm's Shuffle Fixes names, rewritten in place in Apple's code, as the 4G core
# does on 3.1.1 (rainbos-4g's docs/research/album-shuffle.md). 1.3's shuffle 0x94440 is the code 3.1.1's 0x4b5cc was
# ported from, so the bugs and the fixes are the same, with 1.3's registers. Each entry: image offset, the SHA-256 of
# the stock bytes it replaces, and the new instructions, with branches given as (mnemonic, target) and encoded here.
SHUFFLE_FIXES = [
    # Bug 3: the album shuffle's inner loop, 0x946c8 to 0x946fc, swaps work[k] with work[j] where j counts from the
    # album's start, so in the mode that shuffles songs within albums songs move between albums and some play twice
    # while others never play. It now swaps with work[start + j], in a do-while that frees the word for the add. r8
    # is start, sl the album's end, r7 k, r6 the work list (3.1.1: r5); 0xe5978 keeps r8.
    (0x946C8, "07484a18b7481223f97cd1bfcfd09d76b47619d0ca579331c531f766c20ebe81", [
        0xE1A0700A,          # mov r7, sl
        0xE0470008,          # sub r0, r7, r8
        0xE2800001,          # add r0, r0, #1
        ("bl", 0xE5978),     # j in 0 .. k - start
        0xE0800008,          # add r0, r0, r8: j += start
        0xE0862107,          # add r2, r6, r7, lsl #2
        0xE0861100,          # add r1, r6, r0, lsl #2
        0xE5923010,          # ldr r3, [r2, #0x10]
        0xE5910010,          # ldr r0, [r1, #0x10]
        0xE5813010,          # str r3, [r1, #0x10]
        0xE5820010,          # str r0, [r2, #0x10]
        0xE2477001,          # sub r7, r7, #1
        0xE1570008,          # cmp r7, r8
        ("bhi", 0x946CC),
    ]),
    # Bug 2: the random index, 0xe5978, seeds its state at 0x1081e048 once per boot, under the one-time guard at
    # 0x1081e044, with a read of the timer (0xa501c, which branches to 0x55c), and a seed of 0, 0x7fffffff or
    # 0x80000001 stops the generator 0xaf4b4 at 0x7fffffff, so every index is n, one past the end. The state itself now
    # marks that it is seeded, and the seed becomes 1 to 0x40000000; the guard is no longer used. r4 is 0x1081e040.
    (0xE5984, "9c99ff578edb359c6288c6fd59199496b64addde4afb39567430a8d1893ec291", [
        0xE5940008,          # ldr r0, [r4, #8]: the state
        0xE3500000,          # cmp r0, #0
        ("bne", 0xE59B0),
        ("bl", 0xA501C),     # the seed
        0xE3C00103,          # bic r0, r0, #0xc0000000
        0xE2800001,          # add r0, r0, #1
        0xE5840008,          # str r0, [r4, #8]
        ("b", 0xE59B0),
    ]),
]

BRANCH_OPCODES = {"b": 0xEA, "bl": 0xEB, "bne": 0x1A, "bhi": 0x8A}


def fix_bytes(site, words, syms):
    """A fix's instructions: words as they are, (mnemonic, target) branches, with the target an address or the
    name of a routine in the core, and ("addr", name), a core routine's address as a literal word."""
    out = b""
    for i, w in enumerate(words):
        if isinstance(w, tuple) and w[0] == "addr":
            w = syms[w[1]]
        elif isinstance(w, tuple):
            mnemonic, target = w
            target = syms[target] if isinstance(target, str) else target
            w = (BRANCH_OPCODES[mnemonic] << 24) | (branch(site + 4 * i, target, False) & 0xFFFFFF)
        out += struct.pack("<I", w)
    return out
# --- end of shuffle fixes ---


# --- Long audiobook fixes (ticket 0242; the 4G's are ticket 0071) ---
# The limits rainbos-4g's docs/research/audiobook-limits-measured.md measured on 3.1.1, at their 1.3 places (0240).
# Two of the 4G's five are in 1.3 and fixed here: the version 1 mdhd and the last partial block. The seek drift is
# not: 1.3's AAC seek hands the codec the time asked for, and a book resumed at 11:40:00 shows 11:40:02 three seconds
# later. Nor are the chapter limits: the MP4 parser's chapter reader 0x22a680 still caps a book at 127 chapters and
# divides by an integer timescale / 1000, but 1.3's player reads no chapters from the file's table it fills (its
# getter 0x111348 answers 0 chapters), and Next on a book with 200 chapters goes to the next book on stock. The
# findings are in docs/research/video-core-address-map.md. A third fix, for positions past 2^31 samples, is 1.3's own
# (ticket 0265). Each entry as in SHUFFLE_FIXES; a branch's target may be a routine in hooks.S's audiobook block, and
# ("addr", name) is such a routine's address.
AUDIOBOOK_FIXES = [
    # A version 1 mdhd: the MP4 parser's mdhd case refuses any version but 0, so the book does not open. Its branch
    # to the refusal at 0x22bc5c now goes to ab_mdhd_version, which reads version 1 and refuses the rest.
    (0x22BBF0, "bdc142555128920a1210c16ea4c520cb1c3aa9b1bdea8c936777c90371ca4de1", [
        ("bne", "ab_mdhd_version"),
    ]),
    # The last partial block of a file: the track cache's read 0x2038b0 copies any request that reaches the end of
    # the file from the cache, whether the cache holds it or not. With nothing cached at the position it reads
    # through a null pointer (0x203b4c); while the cache is still filling it copies what the unfilled buffer holds.
    # ab_cache_read reads such a request from the disk unless the cache is filled to the end.
    (0x203A10, "2ac0969ee79f0ffc529fb52cd1b001236bad08da0b1faf77cc76d0da994361a8", [
        ("b", "ab_cache_read"),  # was ldr r0, [sp, #8]
    ]),
    # A position past 2^31 samples (ticket 0265): the AAC decoder's seek, which the boot copies from 0x72e80c to
    # 0x40008c08 in fast RAM, finds the frame in 64 bits and then hands the player's sample counter (frame + 1) * 1024
    # as a 32-bit int, through 0x4001dce0, which sign-extends it and stores 0 for a negative one. An AAC book resumed
    # past 2^31 samples (13:31:35 at 44.1 kHz) so starts its counter at 0, and with the version 1 fix one past 2^32
    # samples at the position less 2^32 samples; Now Playing's time counts from that counter. The call becomes a jump
    # to ab_aac_seek_samples, which stores the counter in 64 bits. r0 is frame + 1, r4 the decoder; the decoder's
    # push {r4, r5, r6, lr} is still on the stack for the routine to return through. This covers the AAC path alone.
    # 0x4001dce0's other callers are left as they are: 0x40019104 in fast RAM, and through the veneer 0x8445c,
    # 0x160ab8, 0x160ef0 and 0x1610e4, which look like PCM paths that stay below 2^31, and 0x127cb8, very likely the
    # MP3 seek (its count ends less 529, the MP3 decoder's delay): an MP3 book resumed past 2^31 samples would likely
    # play from 0:00, on stock and with the core. Not confirmed or fixed (docs/research/video-core-address-map.md).
    (0x72E83C, "e7092678f4cb3b08089af7de7aca0f51aff31158c34c429ece15b807eb3dabec", [
        0xE2800001,          # add r0, r0, #1, as stock
        0xE5941004,          # ldr r1, [r4, #4]: the player, was lsl r1, r0, #10
        0xE51FF004,          # ldr pc, [pc, #-4], was ldr r0, [r4, #4]
        ("addr", "ab_aac_seek_samples"),  # was bl 0x4001dce0
    ]),
]
# --- end of long audiobook fixes ---


# --- Now Playing list fix (ticket 0242; the 4G's is ticket 0095) ---
# Apple keeps five order caches of 4 bytes a track for the playing list, and on a list of songs two are copies of a
# third (rainbos-4g's docs/research/now-playing-list-memory.md, ticket 0056). 1.3's three list functions are 3.1.1's
# with the list's fields moved. A branch over the first instruction of each goes to now_playing.c, so the copies are
# not built. Each entry as in AUDIOBOOK_FIXES.
NOW_PLAYING_FIXES = [
    (0x09E57C, "a71b7f89ad007ee11e8d553af7f3ab40b60d3cb7914bbfcb70c3359fdc194574", [
        ("b", "np_position"),     # was push {r0, r1, r2, r4, r5, r6, r7, lr}: entry to position
    ]),
    (0x09A690, "cb2450f37bd96fdbd6b5ca0da7f783e6a195e37f754014852618c0f6593e4d89", [
        ("b", "np_find_id"),      # was push {r4, r5, r6, lr}: ID to entry
    ]),
    (0x1120BC, "e506f1b7eb5c3563131ed686a9d777e4e9c799db0c7793becade44d0afd6048c", [
        ("b", "np_build_order"),  # was push {r4, r5, r6, r7, r8, lr}, which np_build_order_stock runs
    ]),
]
NOW_PLAYING_ROUTINES = ["np_position", "np_find_id", "np_build_order"]
NOW_PLAYING_DISPLACED = ("np_build_order_stock", 0xE92D41F0)
# --- end of Now Playing list fix ---


# --- Fast EQ (ticket 0242; the 4G's is ticket 0069) ---
# Apple's EQ veneer 0x845ac jumps to its fast-RAM EQ 0x40000ed0 through the literal at 0x845b0; the literal becomes
# eq.c's core_eq_run. eqfast.S's two blocks of filter passes replace Apple's EQ code where the boot copies it to fast
# RAM, from the image's block at 0x71619c: the stage and both scaling passes, 0x40000214 to 0x400003c8, and the
# entry, 0x40000ed0 to 0x40000fb8, the rest of each padded with zeros. 1.3's EQ code is 3.1.1's, instruction for
# instruction, with the block's flags in bytes and the rate at the queue's + 0x84. Each entry: image offset, its
# fast-RAM address, the length replaced, the SHA-256 of the stock bytes there, and the block's symbol.
FAST_EQ_VENEER = (0x845B0, 0x40000ED0, "3b0535fd3f6ae8fff5d41c3291086fa41f6a461dd16ea769d45696b796b1434c")
FAST_EQ_IRAM = [
    (0x7163B0, 0x40000214, 0x1B4, "b65fb5b1f534872b468354b157ca438bd7d581fac88ba18ac3ffdf0bf8c8fc99", "eqfast_a"),
    (0x71706C, 0x40000ED0, 0xE8, "4ef14c4c4a6d9fcbfd794a2d73017630f40b940893688731138d933bdb243328", "eqfast_b"),
]
FAST_EQ_OFFSETS = [FAST_EQ_VENEER[0], *(site for site, *_ in FAST_EQ_IRAM)]


def fast_eq_writes(blob, syms, stock):
    site, old, stock_sha256 = FAST_EQ_VENEER
    if stock is not None and struct.unpack_from("<I", stock, site)[0] != old:
        sys.exit(f"the stock binary does not hold the EQ veneer's {old:#x} at {site:#x}")
    writes = [{"image": "osos", "offset": f"{site:#x}", "data": struct.pack("<I", syms["core_eq_run"]).hex(),
               "expect_sha256": stock_sha256}]
    for site, iram, n, stock_sha256, name in FAST_EQ_IRAM:
        code = blob[syms[name] - BASE:syms[name + "_end"] - BASE]
        if len(code) > n:
            sys.exit(f"{name} is {len(code)} bytes; Apple's EQ code at {iram:#x} holds {n}")
        if stock is not None and hashlib.sha256(stock[site:site + n]).hexdigest() != stock_sha256:
            sys.exit(f"the stock binary does not hold Apple's EQ code at {site:#x}")
        writes.append({"image": "osos", "offset": f"{site:#x}", "data": code.ljust(n, b"\0").hex(),
                       "expect_sha256": stock_sha256})
    return writes
# --- end of fast EQ ---


def branch(site, target, link):
    off = (target - (site + 8)) >> 2
    if not -(1 << 23) <= off < (1 << 23):
        sys.exit(f"{target:#x} is out of branch range from {site:#x}")
    return (0xEB000000 if link else 0xEA000000) | (off & 0xFFFFFF)


def model_of(stock):
    """The model whose stock file this is, by its SHA-256, or None."""
    digest = hashlib.sha256(stock).hexdigest()
    return next((m for m in map(model, MODELS) if m.stock_sha256 == digest), None)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--stock", type=Path, help="Apple's Firmware-13.6.3 or Firmware-25.6.3, to check the hook sites "
                                               "against; it also picks the model")
    ap.add_argument("--model", choices=MODELS, help=f"the model whose stock file the patch names, without --stock "
                                                    f"(default {MODEL_5G})")
    ap.add_argument("--version", default=DEV_VERSION,
                    help=f"the release's version, which About shows; {DEV_VERSION!r} when not a release")
    ap.add_argument("--out", type=Path, default=REPO / "build" / "core")
    a = ap.parse_args()
    if not VERSION_RE.fullmatch(a.version):
        sys.exit(f"--version {a.version!r}: up to 4 letters, digits, dots and hyphens, so the About row keeps its label whole")

    stock = target = None
    if a.stock:
        raw = a.stock.read_bytes()
        target = model_of(raw)
        if target is None:
            sys.exit(f"{a.stock} is neither {' nor '.join(model(m).stock for m in MODELS)}")
        if a.model and a.model != target.id:
            sys.exit(f"{a.stock} is {target.id}'s {target.stock}, not {a.model}'s")
        stock = raw[target.image_at:target.image_at + target.image_len]
    else:
        target = model(a.model or MODEL_5G)

    out = a.out
    out.mkdir(parents=True, exist_ok=True)
    version = f'-DRAINBOS_VERSION="{a.version}"'
    # Every C and assembly file in core/: core.c and crash.c, and the API's files beside them.
    objs = []
    for src in sorted(HERE.glob("*.c")):
        objs.append(out / f"{src.stem}.o")
        run(["clang", *CFLAGS, "-DRAINBOS_CORE", "-I", SDK, version, "-c", src, "-o", objs[-1]])
    for src in sorted(HERE.glob("*.S")):
        objs.append(out / f"{src.stem}_s.o")
        run(["clang", "--target=arm-none-eabi", "-mcpu=arm7tdmi", "-marm", "-I", SDK, "-c", src, "-o", objs[-1]])
    elf = out / "core.elf"
    run(["ld.lld", "-T", HERE / "core.ld", "-L", SDK, "--gc-sections", "-Map", out / "core.map",
         "-e", "hook_boot", *(f"--undefined={stub}" for _, _, stub, _ in HOOKS), "--undefined=core_eq_run",
         *(f"--undefined={name}" for name in NOW_PLAYING_ROUTINES),
         "-o", elf, *objs])
    syms = symbols(elf)
    check_instructions(elf, syms)

    blob_path = out / "core.bin"
    run(["arm-none-eabi-objcopy", "-O", "binary", "-j", ".text", "-j", ".rodata", "-j", ".data", elf, blob_path])
    # objcopy stops at the last loaded byte; the link's end includes the alignment after it.
    blob = blob_path.read_bytes()
    blob += bytes(syms["__image_end"] - BASE - len(blob))
    if syms["__image_start"] != BASE or len(blob) != syms["__image_end"] - BASE:
        sys.exit(f"the image is {len(blob):#x} bytes but the link says {syms['__image_end'] - BASE:#x}")

    writes = [{"image": "osos", "offset": f"{BASE:#x}", "data": blob.hex(), "expect": "new"}]
    for site, expected, stub, how in HOOKS:
        if f"{stub}_displaced" in syms:
            (displaced,) = struct.unpack_from("<I", blob, syms[f"{stub}_displaced"] - BASE)
            if displaced != expected:
                sys.exit(f"{stub} runs {displaced:#010x} in place of the {expected:#010x} it replaces at {site:#x}")
        old = struct.pack("<I", expected)
        if stock is not None and stock[site:site + 4] != old:
            sys.exit(f"the stock binary does not hold {expected:#010x} at {site:#x}")
        writes.append({
            "image": "osos",
            "offset": f"{site:#x}",
            "data": struct.pack("<I", branch(site, syms[stub], how == "bl")).hex(),
            "expect_sha256": hashlib.sha256(old).hexdigest(),
        })
    name, expected = NOW_PLAYING_DISPLACED
    (displaced,) = struct.unpack_from("<I", blob, syms[name] - BASE)
    if displaced != expected:
        sys.exit(f"{name} runs {displaced:#010x} in place of the {expected:#010x} it replaces")
    for kind, fixes in (("shuffle", SHUFFLE_FIXES), ("audiobook", AUDIOBOOK_FIXES),
                        ("Now Playing list", NOW_PLAYING_FIXES)):
        for site, stock_sha256, words in fixes:
            data = fix_bytes(site, words, syms)
            if stock is not None and hashlib.sha256(stock[site:site + len(data)]).hexdigest() != stock_sha256:
                sys.exit(f"the stock binary does not hold the code the {kind} fix at {site:#x} replaces")
            writes.append({"image": "osos", "offset": f"{site:#x}", "data": data.hex(), "expect_sha256": stock_sha256})
    writes += fast_eq_writes(blob, syms, stock)

    patch = {
        "format": 1,
        "name": "RainbOS Video core",
        "description": "Safe start, a heap report in RainbOS\\heap.txt, the extension loader, which loads "
                       "RainbOS\\ext\\*.rbx and logs to RainbOS\\load.txt, the crash screen and report, two "
                       "shuffle fixes, an EQ pre-cut that stops the presets clipping, a faster EQ with Apple's "
                       "output, fixes for long audiobooks: version 1 mdhd, positions past 2^31 samples and the "
                       "end of a file read from the disk when the cache does not hold it, a Now Playing list that "
                       "costs 20 bytes a track less, and "
                       f"About's Version row reading \"RainbOS {a.version}\" (tickets 0241, 0242 and 0265).",
        "stock_sha256": target.stock_sha256,
        "writes": writes,
    }
    (out / "rainbos-core.json").write_text(json.dumps(patch, indent=2) + "\n")
    end = syms["__noinit_end"]
    print(f"core for {target.id}: {len(blob)} bytes at {BASE:#x}..{BASE + len(blob):#x}, RAM to {end:#x} of {RAM_LIMIT:#x}")
    print("hooks: " + ", ".join(f"{site:#x} -> {stub} {syms[stub]:#x}" for site, _, stub, _ in HOOKS))
    print(f"wrote {out / 'rainbos-core.json'}")


if __name__ == "__main__":
    main()
