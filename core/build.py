#!/usr/bin/env python3
"""Builds the RainbOS Video core into a patch file for the installer.

    python3 core/build.py [--stock Firmware-13.6.3 | --model ipod-video-5g] [--version 0.1] [--out build/core]

Compiles every .c and .S file in core/ for the ARM7TDMI in ARM state with Apple's clang, links them at 0x736000
with ld.lld against the symbol file sdk/apple.ld, refuses any instruction the ARM7TDMI cannot run, and writes
`rainbos-core.json`: the linked core appended to osos, and a `bl` or `b` into it at each hook site. Each hook site's
write carries the SHA-256 of the stock instruction it replaces, which the installer checks before writing.

One core serves both Video models: the 5G's Firmware-13.6.3 (the same file as Firmware-20.6.3) and the 5.5G's
Firmware-25.6.3 hold the same osos bytes up to the end of Apple's code, so every write is the same on both. The core
starts at 0x736000, past the end of either stock osos. The patch names the model's stock file by its SHA-256, so it is
built for one model at a time: the one whose file --stock is, or else --model (default ipod-video-5g). The two models'
patches differ in that hash alone. With --stock, the build also checks the hook sites against the stock binary.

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
    # Apple's exception vectors, on both cores (crash.S): each `b` to Apple's handler, which calls 0x90494 with the
    # kind, becomes a `b` to the crash screen's entry.
    (0x000004, 0xEA000067, "crash_undef", "b"),     # b 0x1a8: undefined instruction
    (0x00000C, 0xEA00006B, "crash_prefetch", "b"),  # b 0x1c0: prefetch abort
    (0x000010, 0xEA000070, "crash_data", "b"),      # b 0x1d8: data abort
]
DEV_VERSION = "dev"
VERSION_RE = re.compile(r"[0-9A-Za-z.\-]{1,4}")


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
         "-e", "hook_boot", *(f"--undefined={stub}" for _, _, stub, _ in HOOKS),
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

    patch = {
        "format": 1,
        "name": "RainbOS Video core",
        "description": "Safe start, a heap report in RainbOS\\heap.txt, the extension loader, which loads "
                       "RainbOS\\ext\\*.rbx and logs to RainbOS\\load.txt, the crash screen and report, and "
                       f"About's Version row reading \"RainbOS {a.version}\" (ticket 0241).",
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
