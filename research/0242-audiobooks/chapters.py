#!/usr/bin/env python3
"""Adds a QuickTime chapter track to a testlib audiobook, for measuring the chapter cap. From rainbos-4g's
research/0052-audiobooks (ticket 0052).

chapters.py <in.m4b> <out.m4b> <chapters> [timescale]

The input is a `testlib m4b` file (ftyp, moov with one audio trak, mdat). The output keeps its audio and adds what
iTunes writes for chapters: a `tref`/`chap` box in the audio trak naming track 2, and a disabled `text` trak whose
samples are the chapter titles ("Chapter 1" ...), each chapter the same length, in a second chunk after the audio.
The chapter track's timescale defaults to 1000.
"""
import struct
import sys


def box(kind, body):
    return struct.pack(">I4s", 8 + len(body), kind) + body


def full(kind, version, flags, body):
    return box(kind, struct.pack(">I", version << 24 | flags) + body)


def children(b, off, end):
    while off < end:
        size, kind = struct.unpack(">I4s", b[off:off + 8])
        yield kind, off, size
        off += size


def find(b, path, off=0, end=None):
    end = len(b) if end is None else end
    for kind, o, size in children(b, off, end):
        if kind == path[0]:
            return (o, size) if len(path) == 1 else find(b, path[1:], o + 8, o + size)
    raise KeyError(path)


def main():
    src, dst, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
    ts = int(sys.argv[4]) if len(sys.argv) > 4 else 1000
    d = open(src, "rb").read()
    ftyp_o, ftyp_s = find(d, [b"ftyp"])
    moov_o, moov_s = find(d, [b"moov"])
    mdat_o, mdat_s = find(d, [b"mdat"])
    mvhd_o, mvhd_s = find(d, [b"moov", b"mvhd"])
    trak_o, trak_s = find(d, [b"moov", b"trak"])
    mvhd = bytearray(d[mvhd_o:mvhd_o + mvhd_s])
    movie_scale, movie_len = struct.unpack(">II", mvhd[20:28])
    struct.pack_into(">I", mvhd, mvhd_s - 4, 3)  # next track id

    # The audio trak, with tref/chap after tkhd.
    trak = d[trak_o + 8:trak_o + trak_s]
    tkhd_size = struct.unpack(">I", trak[:4])[0]
    audio_trak_body = trak[:tkhd_size] + box(b"tref", box(b"chap", struct.pack(">I", 2))) + trak[tkhd_size:]

    # Chapter samples: u16 length, UTF-8 title, then an encd box as iTunes writes.
    encd = struct.pack(">I4sI", 12, b"encd", 0x100)
    samples = [struct.pack(">H", len(t)) + t + encd for t in (f"Chapter {i + 1}".encode() for i in range(n))]
    total_ms = movie_len * 1000 // movie_scale
    total = total_ms * ts // 1000
    delta = total // n

    def text_trak(text_offset):
        tkhd = struct.pack(">IIIII", 0, 0, 2, 0, total_ms) + bytes(8) + struct.pack(">HHHH", 0, 0, 0, 0)
        tkhd += struct.pack(">9I", 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000) + struct.pack(">II", 0, 0)
        mdhd = struct.pack(">IIII", 0, 0, ts, delta * n) + struct.pack(">HH", 0x55c4, 0)
        hdlr = struct.pack(">I4s", 0, b"text") + bytes(12) + b"Chapters\0"
        # QuickTime text sample description: display flags, justification, colours, box, font, name.
        tx3 = bytes(6) + struct.pack(">H", 1)
        tx3 += struct.pack(">IIHHH", 0, 0, 0, 0, 0) + bytes(8) + bytes(8) + struct.pack(">HHBBHHH", 0, 0, 0, 0, 0, 0, 0)
        tx3 += b"\0"
        stsd = struct.pack(">I", 1) + box(b"text", tx3)
        stts = struct.pack(">III", 1, n, delta)
        stsc = struct.pack(">IIII", 1, 1, n, 1)
        stsz = struct.pack(">II", 0, n) + b"".join(struct.pack(">I", len(s)) for s in samples)
        stco = struct.pack(">II", 1, text_offset)
        stbl = (full(b"stsd", 0, 0, stsd) + full(b"stts", 0, 0, stts) + full(b"stsc", 0, 0, stsc)
                + full(b"stsz", 0, 0, stsz) + full(b"stco", 0, 0, stco))
        dinf = box(b"dinf", full(b"dref", 0, 0, struct.pack(">I", 1) + full(b"url ", 0, 1, b"")))
        minf = box(b"minf", box(b"gmhd", full(b"gmin", 0, 0, struct.pack(">HHHHHH", 0x40, 0x8000, 0x8000, 0x8000, 0, 0)))
                   + dinf + box(b"stbl", stbl))
        mdia = box(b"mdia", full(b"mdhd", 0, 0, mdhd) + full(b"hdlr", 0, 0, hdlr) + minf)
        return box(b"trak", full(b"tkhd", 0, 0, tkhd) + mdia)

    def moov(shift, text_offset):
        body = bytearray(audio_trak_body)
        # Shift the audio stco entries by how far mdat moved.
        o, s = find(bytes(body), [b"mdia", b"minf", b"stbl", b"stco"])
        count = struct.unpack(">I", body[o + 12:o + 16])[0]
        for k in range(count):
            p = o + 16 + 4 * k
            struct.pack_into(">I", body, p, struct.unpack(">I", body[p:p + 4])[0] + shift)
        return box(b"moov", bytes(mvhd) + box(b"trak", bytes(body)) + text_trak(text_offset))

    head_len = ftyp_s + len(moov(0, 0))
    shift = head_len - moov_o - moov_s  # the old mdat started right after the old moov
    audio = d[mdat_o + 8:mdat_o + mdat_s]
    text_offset = head_len + 8 + len(audio)
    text = b"".join(samples)
    out = d[ftyp_o:ftyp_o + ftyp_s] + moov(shift, text_offset) + box(b"mdat", audio + text)
    assert len(out) == head_len + 8 + len(audio) + len(text)
    open(dst, "wb").write(out)
    print(f"{dst}: {n} chapters of {delta} units at timescale {ts}, {len(out)} bytes, length {total_ms} ms")


main()
