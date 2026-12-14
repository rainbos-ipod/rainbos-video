#!/usr/bin/env python3
"""Builds a Video firmware partition image with a RainbOS patch applied, for rainbow-emu.

    python3 tools/firmware_image.py --stock Firmware-13.6.3 --patch build/core/rainbos-core.json --out area.bin

The installer builds the firmware area a player gets; until it knows the Video (ticket 0185), the tests use this
stand-in. It checks every write against the stock bytes it expects, as the installer does, writes the patch into
osos, and lays the images out again: osos grows past the start of rsrc, which follows it with no gap, so rsrc and
aupd move along to the next device sector after osos's end, each with its leading block, and their directory entries
follow them. osos's length and byte sum are rewritten, and its data padded to whole device sectors, 512 bytes on the
5G and 2048 on the 5.5G, as Apple pads it. The sector size is the one at which osos's bytes sum to its directory
checksum, as rainbow-emu and iPod5.5Firm find it. docs/research/video-firmware-layout.md has the layout.

The image holds Apple's code: it is a build product, never committed.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

ENTRY_BYTES = 40
# Fields of a directory entry, as word offsets: device offset, length and byte sum.
DEV_OFFSET, LENGTH, CHECKSUM = 12, 16, 28


def entries(fw):
    """The directory's offset and its entries, as (offset of the entry, name)."""
    directory = struct.unpack_from("<I", fw, 0x104)[0] + 0x200
    out = []
    at = directory
    while fw[at:at + 4] == b"!ATA":
        out.append((at, fw[at + 4:at + 8][::-1].decode()))
        at += ENTRY_BYTES
    return out


def sector_size(fw, entry):
    dev, length, checksum = (struct.unpack_from("<I", fw, entry + o)[0] for o in (DEV_OFFSET, LENGTH, CHECKSUM))
    for size in (0x800, 0x200):
        if sum(fw[dev + size:dev + size + length]) & 0xFFFFFFFF == checksum:
            return size
    sys.exit("no sector size makes osos's bytes sum to its checksum")


def apply(osos, patch):
    """osos with the patch's writes, each checked against what it expects."""
    stock_len = len(osos)
    out = bytearray(osos)
    for w in patch["writes"]:
        if w["image"] != "osos":
            sys.exit(f"a write to {w['image']}, not osos")
        offset, data = int(w["offset"], 16), bytes.fromhex(w["data"])
        if w.get("expect") == "new":
            if offset < stock_len:
                sys.exit(f"a new write at {offset:#x} lands inside the stock osos, {stock_len:#x} bytes")
        elif hashlib.sha256(osos[offset:offset + len(data)]).hexdigest() != w["expect_sha256"]:
            sys.exit(f"the stock osos does not hold what the write at {offset:#x} expects")
        if len(out) < offset + len(data):
            out.extend(bytes(offset + len(data) - len(out)))
        out[offset:offset + len(data)] = data
    return bytes(out)


def build(stock, patch):
    fw = bytearray(stock)
    listed = entries(fw)
    names = [name for _, name in listed]
    if names[0] != "osos":
        sys.exit(f"the first image is {names[0]}, not osos")
    osos_entry = listed[0][0]
    size = sector_size(fw, osos_entry)
    dev, length = (struct.unpack_from("<I", fw, osos_entry + o)[0] for o in (DEV_OFFSET, LENGTH))
    osos = apply(bytes(fw[dev + size:dev + size + length]), patch)
    osos += bytes(-len(osos) % size)
    # Each later image with its leading block, as it is in the stock file.
    later = []
    for at, _ in listed[1:]:
        d, n = (struct.unpack_from("<I", fw, at + o)[0] for o in (DEV_OFFSET, LENGTH))
        later.append((at, bytes(fw[d:d + size + n])))
    out = fw[:dev + size] + osos
    struct.pack_into("<I", out, osos_entry + LENGTH, len(osos))
    struct.pack_into("<I", out, osos_entry + CHECKSUM, sum(osos) & 0xFFFFFFFF)
    for at, extent in later:
        out += bytes(-len(out) % size)
        struct.pack_into("<I", out, at + DEV_OFFSET, len(out))
        out += extent
    return bytes(out), size


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--stock", type=Path, required=True, help="Apple's Firmware-13.6.3 or Firmware-25.6.3")
    ap.add_argument("--patch", type=Path, required=True, action="append", help="a patch file; may be given again")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    stock = a.stock.read_bytes()
    for p in a.patch:
        patch = json.loads(p.read_text())
        if patch["stock_sha256"] != hashlib.sha256(stock).hexdigest():
            sys.exit(f"{p} is for another stock file than {a.stock}")
    merged = {"writes": [w for p in a.patch for w in json.loads(p.read_text())["writes"]]}
    out, size = build(stock, merged)
    a.out.write_bytes(out)
    print(f"{a.out}: {len(out)} bytes, {size}-byte sectors")


if __name__ == "__main__":
    main()
