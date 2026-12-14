#!/usr/bin/env python3
"""The long audiobook fixes in rainbow-emu on the Video 5G (ticket 0242).

    python3 core/test_audiobooks.py

Builds the core and a firmware image with it, and testlib's long audiobook set, 21 silent books of 4 to 28 hours,
with the scripts in research/0242-audiobooks: database bookmarks a minute and 20 minutes before each book's end, and
a book with a QuickTime chapter track of 200 chapters. Each run opens Music > Audiobooks, starts a book and saves Now
Playing; the test reads the elapsed and remaining time off the screen by the hash of each glyph, recorded from
screens checked by eye. Stock 1.3 and the core each run:

- v1: the 4 h book whose mdhd is version 1. Stock refuses it and goes back to the main menu; the core plays it.
- end1, end19: the 12 h 22.05 kHz stereo book and the 4 h 44.1 kHz stereo book, resumed a minute before their end.
  Stock stops the first early and does not start the second: the reads that reach the end of the file come from a
  cache that does not hold it. The core plays both on.
- past2_31: the 14 h 44.1 kHz mono book resumed at 13:40:00, past 2^31 samples. Stock starts it at 0:00: its AAC seek
  hands the player's sample counter a 32-bit int, which is negative there (ticket 0265). The core plays it from
  13:40:00.
- past2_32 (core alone, since stock refuses the book): the 28 h 44.1 kHz stereo version 1 book resumed at 27:59:00,
  past 2^32 samples, where the 32-bit count wrapped to 0:55:50. The core plays it from 27:59:00.

Two more runs, on stock alone, show that two of the 4G's limits are not in 1.3: the 12 h 44.1 kHz mono book resumed
at 11:40:00 shows 11:40 and a few seconds, not 3.1.1's 18 s early, and Next on the 200-chapter book goes to the next
book, since 1.3 does not step through a file's chapter track.

Books at 22.05 kHz advance two seconds a second in rainbow-emu. The patches are the same bytes on the 5G and the
5.5G (test_e2e.py checks that), so the runs use the 5G alone. Needs what test_e2e.py needs. Everything it writes goes
under build/audiobooks.
"""

import hashlib
import re
import shutil
import subprocess
import sys
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, REPO, STOCK, TESTLIB  # noqa: E402
from test_e2e import Emulator, firmware_image, png_pixels, run  # noqa: E402

WORK = REPO / "build/audiobooks"
RESEARCH = REPO / "research/0242-audiobooks"
STOCK_5G = STOCK[MODEL_5G]

# Now Playing's time row, rows 214 to 229: the elapsed time on the left, the remaining time on the right. A pixel is
# ink below 64 of 255; each glyph is told by the SHA-256 of its columns, recorded from screens checked by eye.
TIME_ROWS = range(214, 230)
TIME_SPLIT_X = 160
INK = 64
GLYPHS = {
    "f04c5dfa758f": "0", "5c492087bef5": "1", "8bc79d338f63": "2", "c89fa35966d3": "3", "e66a4eaa108e": "4",
    "66f4f81c7f75": "5", "213a358c350e": "6", "7415cfa74860": "7", "06403a13b7d1": "8", "819440179e7c": "9",
    "c45c10954db7": ":", "ba1ac27be2ec": "-",
}
# The title row, rows 75 to 95.
TITLE_ROWS = range(75, 95)

# The Audiobooks list in title order, as testlib's manifest gives it.
END_22K, ACCURATE, PAST_2_31, LONG_V1, CHAPTER_BOOK, END_44K, VERSION_1 = 1, 2, 6, 15, 16, 19, 20
BOOK_SECONDS = {END_22K: 12 * 3600, ACCURATE: 12 * 3600, PAST_2_31: 14 * 3600, LONG_V1: 28 * 3600, END_44K: 4 * 3600,
                VERSION_1: 4 * 3600}
# Choose English, then Music > Audiobooks, Music's eighth row.
AUDIOBOOKS = ("wait 5s\npress select\nwait 1s\npress select\nwait 1s\nturn 36\nwait 300ms\npress select\n"
              "wait 1s\n")
# A few rows at a time: 1.3 moves a row for five wheel positions given at once and then a pause; over longer runs
# of turns it moves more, so the books are chosen near either end of the list.
ROW_DOWN = "turn 5\nwait 500ms\n"
ROW_UP = "turn -5\nwait 500ms\n"


def from_top(index):
    return AUDIOBOOKS + "turn 1\nwait 300ms\n" + ROW_DOWN * index


def from_bottom(rows_up):
    return AUDIOBOOKS + "turn 200\nwait 500ms\nturn -1\nwait 300ms\n" + ROW_UP * rows_up


START = "screenshot list.png\npress select\nwait 3s\nscreenshot a.png\n"


def seconds(text):
    if not re.fullmatch(r"-?\d+(:\d\d)+", text):
        return None
    total = 0
    for part in text.lstrip("-").split(":"):
        total = total * 60 + int(part)
    return -total if text.startswith("-") else total


def now_playing_times(png):
    """Now Playing's elapsed and remaining time in seconds, read off a screenshot, or None where the screen shows
    no time there."""
    pixels, channels = png_pixels(png.read_bytes())
    ink = [[sum(row[x * channels:(x + 1) * channels]) < INK * channels for x in range(len(row) // channels)]
           for row in pixels]
    cols = ["".join("1" if ink[y][x] else "0" for y in TIME_ROWS) for x in range(len(ink[0]))]
    left, right, cur, start = "", "", [], 0
    for x, col in enumerate(cols + ["0" * len(TIME_ROWS)]):
        if "1" in col:
            if not cur:
                start = x
            cur.append(col)
        elif cur:
            ch = GLYPHS.get(hashlib.sha256("/".join(cur).encode()).hexdigest()[:12], "?")
            if start < TIME_SPLIT_X:
                left += ch
            else:
                right += ch
            cur = []
    return seconds(left), seconds(right)


def title(png):
    pixels, _ = png_pixels(png.read_bytes())
    return hashlib.sha256(b"".join(pixels[y] for y in TITLE_ROWS)).hexdigest()


def clone(src, dst):
    """A copy of a disk image, as an APFS clone where the file system has them."""
    dst.unlink(missing_ok=True)
    if subprocess.run(["cp", "-c", str(src), str(dst)], capture_output=True).returncode != 0:
        shutil.copyfile(src, dst)


class AudiobooksInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for p in (STOCK_5G, EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see test_e2e.py's docstring")
        WORK.mkdir(parents=True, exist_ok=True)
        run(sys.executable, HERE / "build.py", "--stock", STOCK_5G, "--out", WORK / "core")
        area = firmware_image(STOCK_5G, WORK / "core/rainbos-core.json", WORK / "area.bin")

        books = WORK / "books.img"
        run(TESTLIB, "--tracks", 10, "--audio", "--audiobooks", "--out", books)
        disks = {"books": books}
        for minutes in (1, 20):
            disks[f"bm{minutes}"] = WORK / f"bm{minutes}.img"
            clone(books, disks[f"bm{minutes}"])
            run(sys.executable, RESEARCH / "bookmark.py", disks[f"bm{minutes}"], minutes)
        # A 4 h, 22.05 kHz mono book of 200 chapters of 72 s, in place of the 4 h version 1 book, resumed at the start
        # of chapter 126, 2:30:00. It takes index 16 of the list and the 4 h books move down one.
        base = WORK / "base4h.m4b"
        run(TESTLIB, "m4b", "--hours", 4, "--rate", 22050, "--channels", 1, "--out", base)
        m4b, chap = WORK / "chap200.m4b", WORK / "chap200.img"
        run(sys.executable, RESEARCH / "chapters.py", base, m4b, 200)
        run(TESTLIB, "--tracks", 10, "--audio", "--audiobooks", "--add", f"iPod_Control/Music/F31/B04H22C1.m4b={m4b}",
            "--out", chap)
        run(sys.executable, RESEARCH / "dbpatch.py", chap, "F30:B04H44S1.m4b", "F31:B04H22C1.m4b", m4b,
            "4 h 22.05 kHz 200 chapters".ljust(27))
        run(sys.executable, RESEARCH / "bookmark.py", chap, "at:9000000")
        disks["chap200"] = chap

        firmware = {"stock": STOCK_5G, "core": area}
        jobs = []
        for fw in firmware:
            jobs.append((f"{fw}-v1", fw, "books", from_bottom(0) + START))
            jobs.append((f"{fw}-end1", fw, "bm1", from_top(END_22K) + START + "wait 17s\nscreenshot b.png\n"))
            jobs.append((f"{fw}-end19", fw, "bm1", from_bottom(1) + START + "wait 50s\nscreenshot b.png\n"))
            jobs.append((f"{fw}-past2_31", fw, "bm20", from_top(PAST_2_31) + START))
        jobs.append(("core-past2_32", "core", "bm1", from_bottom(20 - LONG_V1) + START))
        jobs.append(("stock-accurate", "stock", "bm20", from_top(ACCURATE) + START))
        jobs.append(("stock-chapters", "stock", "chap200", from_bottom(4) + START + "press next\nwait 2500ms\n"
                                                                                       "screenshot next.png\n"))
        cls.emu = Emulator(WORK)
        with ThreadPoolExecutor(len(jobs)) as pool:
            list(pool.map(lambda j: cls.emu.boot(j[0], MODEL_5G, firmware[j[1]], disks[j[2]], j[3]), jobs))
        cls.times = {name: {p.stem: now_playing_times(p) for p in (WORK / name).glob("*.png")} for name, *_ in jobs}

    def assertPlaying(self, times, book, at, msg):
        elapsed, remaining = times
        self.assertIsNotNone(elapsed, msg)
        self.assertIn(elapsed, at, msg)
        self.assertAlmostEqual(elapsed - remaining, BOOK_SECONDS[book], delta=1, msg=msg)

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)

    def test_stock_refuses_a_version_1_book_and_the_core_plays_it(self):
        self.assertEqual(self.times["stock-v1"]["a"], (None, None))
        self.assertPlaying(self.times["core-v1"]["a"], VERSION_1, range(1, 5), "core-v1")

    def test_stock_stops_a_book_resumed_a_minute_before_its_end_and_the_core_plays_on(self):
        end = BOOK_SECONDS[END_22K]
        self.assertPlaying(self.times["stock-end1"]["a"], END_22K, range(end - 58, end - 54), "stock-end1")
        self.assertEqual(self.times["stock-end1"]["b"], (None, None))
        self.assertPlaying(self.times["core-end1"]["a"], END_22K, range(end - 58, end - 54), "core-end1")
        self.assertPlaying(self.times["core-end1"]["b"], END_22K, range(end - 26, end - 18), "core-end1")

    def test_stock_does_not_start_a_book_resumed_in_its_last_block_and_the_core_plays_it_to_the_end(self):
        end = BOOK_SECONDS[END_44K]
        self.assertEqual(self.times["stock-end19"]["a"], (None, None))
        self.assertEqual(self.times["stock-end19"]["b"], (None, None))
        self.assertPlaying(self.times["core-end19"]["a"], END_44K, range(end - 60, end - 55), "core-end19")
        self.assertPlaying(self.times["core-end19"]["b"], END_44K, range(end - 10, end - 4), "core-end19")

    def test_stock_restarts_a_book_resumed_past_2_31_samples_and_the_core_resumes_it(self):
        bookmark = BOOK_SECONDS[PAST_2_31] - 20 * 60
        self.assertPlaying(self.times["stock-past2_31"]["a"], PAST_2_31, range(1, 5), "stock-past2_31")
        self.assertPlaying(self.times["core-past2_31"]["a"], PAST_2_31, range(bookmark + 1, bookmark + 5),
                           "core-past2_31")

    def test_the_core_resumes_a_version_1_book_past_2_32_samples(self):
        bookmark = BOOK_SECONDS[LONG_V1] - 60
        self.assertPlaying(self.times["core-past2_32"]["a"], LONG_V1, range(bookmark + 1, bookmark + 5),
                           "core-past2_32")

    def test_stock_shows_a_resumed_position_without_the_drift_of_3_1_1(self):
        bookmark = BOOK_SECONDS[ACCURATE] - 20 * 60
        self.assertPlaying(self.times["stock-accurate"]["a"], ACCURATE, range(bookmark + 1, bookmark + 5),
                           "stock-accurate")

    def test_next_on_a_book_with_a_chapter_track_goes_to_the_next_book_on_stock(self):
        self.assertNotEqual(title(WORK / "stock-chapters/a.png"), title(WORK / "stock-chapters/next.png"))
        self.assertEqual(self.times["stock-chapters"]["a"][0] // 60, 150)


if __name__ == "__main__":
    unittest.main(verbosity=2)
