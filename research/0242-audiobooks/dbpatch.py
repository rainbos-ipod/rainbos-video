#!/usr/bin/env python3
"""Points one audiobook's database entry at another file, in place: for books the generator does not make. From
rainbos-4g's research/0052-audiobooks (ticket 0052).

dbpatch.py <image> <old file name> <new file name> <m4b file> <title>

The new name and title must have the same lengths as the old ones, so the database keeps its layout. Sets the
size (mhit+0x24), length (+0x28) and sample rate (+0x3c) from the m4b's mvhd and mp4a entry.
"""
import mmap, struct, sys
img, old, new, m4b, title = sys.argv[1:6]
assert len(old) == len(new)
d = open(m4b, "rb").read()
mv = d.find(b"mvhd")
scale, dur = struct.unpack(">II", d[mv + 16:mv + 24])
rate = struct.unpack(">I", d[d.find(b"mp4a") + 28:d.find(b"mp4a") + 32])[0] >> 16
with open(img, "r+b") as f:
    m = mmap.mmap(f.fileno(), 0)
    loc = m.find(old.encode("utf-16-le"))
    assert loc > 0 and m.find(old.encode("utf-16-le"), loc + 1) < 0
    m[loc:loc + 2 * len(new)] = new.encode("utf-16-le")
    hit = m.rfind(b"mhit", 0, loc)
    t = m.find(b"mhod", hit)
    # The title is the first string mhod after the header; find its text and overwrite it at the same length.
    while struct.unpack("<I", m[t + 12:t + 16])[0] != 1:
        t += struct.unpack("<I", m[t + 8:t + 12])[0]
    n = struct.unpack("<I", m[t + 28:t + 32])[0] // 2
    assert len(title) == n, f"title must be {n} characters"
    m[t + 40:t + 40 + 2 * n] = title.encode("utf-16-le")
    struct.pack_into("<I", m, hit + 0x24, len(d))
    struct.pack_into("<I", m, hit + 0x28, dur * 1000 // scale)
    struct.pack_into("<I", m, hit + 0x3c, rate << 16)
    m.flush()
    print(f"mhit at {hit:#x}: {new}, {len(d)} bytes, {dur * 1000 // scale} ms, {rate} Hz, title {title!r}")
