#!/usr/bin/env python3
"""Sets the bookmark (mhit+0x6c, ms) of every audiobook in a testlib image's iTunesDB, in place, and marks each
book as one whose position is remembered (mhit+0xb1) and that Shuffle skips (mhit+0xb0), as iTunes marks audiobooks.

bookmark.py <image> <minutes before the end>   or   bookmark.py <image> at:<ms>

From rainbos-4g's research/0052-audiobooks/bookmark.py. 3.1.1 resumes a book from +0x6c alone; 1.3 resumes it only
when +0xb1 is set (V in rainbow-emu, ticket 0242). Length comes from mhit+0x28.
"""
import mmap
import struct
import sys

path, how = sys.argv[1], sys.argv[2]
with open(path, "r+b") as f:
    m = mmap.mmap(f.fileno(), 0)
    db = m.find(b"mhbd")
    end = db + struct.unpack_from("<I", m, db + 8)[0]
    at = db
    while True:
        at = m.find(b"mhit", at + 4, end)
        if at < 0:
            break
        if m[at + 0x18:at + 0x1c] != b" B4M":  # stored little-endian
            continue
        length = struct.unpack_from("<I", m, at + 0x28)[0]
        mark = int(how[3:]) if how.startswith("at:") else length - int(how) * 60000
        struct.pack_into("<I", m, at + 0x6c, mark)
        m[at + 0xb0] = 1
        m[at + 0xb1] = 1
        print(f"mhit at {at:#x}: length {length} ms, bookmark {mark} ms")
    m.flush()
