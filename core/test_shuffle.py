#!/usr/bin/env python3
"""The shuffle fixes in rainbow-emu on the Video 5G (ticket 0242).

    python3 core/test_shuffle.py

Builds the core and four firmware images, stock 1.3 and the core, each with one of two test patches that the test
writes itself from the stock binary and which are never part of the core:

- mix: the seed read 0x55c returns 0x1e3779b1, and the shuffle's start reads the hidden settings byte + 0x93 as 1
  (`mov r3, #1` at 0xb4120), so Settings > Shuffle > Albums shuffles the songs inside each album: the mode Bug 3
  breaks. Album Mix sets that byte on the 4G; on the Video no extension sets it yet.
- zero: the seed read returns 0, a seed that stops Apple's generator: Bug 2.

Each run boots a 40-track testlib library of four albums (8, 10, 10 and 12 tracks of one second), starts Shuffle
Songs, saves Now Playing and presses Next 39 times, saving each screen; it logs the random state at 0x1081e048 each
time the random index 0xe5978 has seeded it. The test reads the play order from the title and album rows of the
screens. The patches are the same bytes on the 5G and the 5.5G (test_e2e.py checks that), so the runs use the 5G
alone. Needs what test_e2e.py needs. Everything it writes goes under build/shuffle.
"""

import hashlib
import json
import re
import struct
import sys
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, REPO, STOCK, TESTLIB  # noqa: E402
from models import model  # noqa: E402
from test_e2e import Emulator, png_pixels, run  # noqa: E402

WORK = REPO / "build/shuffle"
STOCK_5G = STOCK[MODEL_5G]
IMAGE_AT, IMAGE_LEN = model(MODEL_5G).image_at, model(MODEL_5G).image_len
TRACKS = 40
ALBUMS = 4
# The test patches: the seed read 0x55c becomes `ldr r0, [pc]`, `bx lr` and the seed; the shuffle's start reads
# the hidden byte as 1.
SEED_READ = 0x55C
MIX_SEED = 0x1E3779B1
HIDDEN_READ = 0xB4120
STATE = 0x1081E048
SEEDED = 0xE59B0
# Now Playing's title and album rows, rows 79 to 91 and 137 to 149 of the screen.
TITLE_ROWS = range(75, 95)
ALBUM_ROWS = range(133, 153)
# Choose English; Settings, then Shuffle, Settings' third row, twice to Albums; back to the main menu and down one
# row from Settings to Shuffle Songs. The zero run starts Shuffle Songs, the main menu's sixth row, with Shuffle off.
BOOT = f"probe-define state {STATE:#x} w32\nprobe-at {SEEDED:#x} state\nwait 5s\nprobe state\npress select\nwait 1s\n"
ALBUMS_SETTING = ("turn 21\nwait 500ms\npress select\nwait 1s\nturn 11\nwait 500ms\npress select\nwait 500ms\n"
                  "press select\nwait 500ms\npress menu\nwait 1s\nturn 6\nwait 500ms\n")
TO_SHUFFLE_SONGS = "turn 26\nwait 500ms\n"
PLAY = "press select\nwait 500ms\n" + "".join(f"screenshot n{i:02d}.png\npress next\nwait 200ms\n"
                                             for i in range(1, TRACKS + 1))


def test_patch(stock, seed, hidden):
    """A patch of the test's own instructions, each write checked against the stock bytes it replaces."""
    osos = stock[IMAGE_AT:IMAGE_AT + IMAGE_LEN]
    writes = []

    def write(offset, data):
        writes.append({"image": "osos", "offset": f"{offset:#x}", "data": data.hex(),
                       "expect_sha256": hashlib.sha256(osos[offset:offset + len(data)]).hexdigest()})

    write(SEED_READ, struct.pack("<III", 0xE59F0000, 0xE12FFF1E, seed))
    if hidden:
        write(HIDDEN_READ, struct.pack("<I", 0xE3A03001))
    return {"format": 1, "name": "shuffle test", "stock_sha256": hashlib.sha256(stock).hexdigest(), "writes": writes}


def row_hash(pixels, rows):
    return hashlib.sha256(b"".join(pixels[y] for y in rows)).hexdigest()


class ShuffleInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for p in (STOCK_5G, EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see test_e2e.py's docstring")
        WORK.mkdir(parents=True, exist_ok=True)
        run(sys.executable, HERE / "build.py", "--stock", STOCK_5G, "--out", WORK / "core")
        stock = STOCK_5G.read_bytes()
        library = WORK / "lib40.img"
        run(TESTLIB, "--tracks", TRACKS, "--audio", "--out", library)
        jobs = []
        for test, seed, hidden, script in (("mix", MIX_SEED, True, ALBUMS_SETTING),
                                           ("zero", 0, False, TO_SHUFFLE_SONGS)):
            patch = WORK / f"{test}.json"
            patch.write_text(json.dumps(test_patch(stock, seed, hidden)))
            for fw, patches in (("stock", [patch]), ("core", [WORK / "core/rainbos-core.json", patch])):
                image = WORK / f"{fw}-{test}.bin"
                run(sys.executable, REPO / "tools/firmware_image.py", "--stock", STOCK_5G,
                    *(a for p in patches for a in ("--patch", p)), "--out", image)
                jobs.append((f"{fw}-{test}", image, BOOT + script + PLAY))
        cls.emu = Emulator(WORK)
        with ThreadPoolExecutor(len(jobs)) as pool:
            list(pool.map(lambda j: cls.emu.boot(j[0], MODEL_5G, j[1], library, j[2]), jobs))
        cls.order, cls.states = {}, {}
        for name, _, _ in jobs:
            titles, albums = [], []
            for i in range(1, TRACKS + 1):
                shot = WORK / name / f"n{i:02d}.png"
                pixels, _ = png_pixels(shot.read_bytes()) if shot.exists() else ([b""] * 240, 3)
                titles.append(row_hash(pixels, TITLE_ROWS))
                albums.append(row_hash(pixels, ALBUM_ROWS))
            cls.order[name] = titles, albums
            cls.states[name] = [int(v, 16) for v in re.findall(r"CPU at 0x000e59b0: probe state \S+ = (0x[0-9a-f]+)",
                                                                cls.emu.logs[name])]

    def runs(self, name):
        """The album of each track in play order, as runs of the same album."""
        albums = self.order[name][1]
        return [a for i, a in enumerate(albums) if i == 0 or albums[i - 1] != a]

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)
            self.assertRegex(log, r"probe state 0x1081e048 = 0x0 ", f"{name}: the state is not zero before shuffling")

    def test_stock_moves_songs_between_albums_in_the_hidden_mode(self):
        self.assertGreater(len(self.runs("stock-mix")), ALBUMS)

    def test_the_core_keeps_each_album_whole_and_plays_every_song_once(self):
        titles, _ = self.order["core-mix"]
        runs = self.runs("core-mix")
        self.assertEqual(len(set(titles)), TRACKS)
        self.assertEqual(len(runs), ALBUMS)
        self.assertEqual(len(set(runs)), ALBUMS)
        # The songs inside the albums are shuffled: the order is not the database's, which stock-zero plays.
        self.assertNotEqual(titles, self.order["stock-zero"][0])

    def test_a_seed_of_zero_stops_the_stock_generator_and_nothing_is_shuffled(self):
        states = self.states["stock-zero"]
        self.assertGreater(len(states), 10)
        self.assertEqual(states[0], 0)
        self.assertEqual(set(states[1:]), {0x7FFFFFFF})
        self.assertEqual(len(self.runs("stock-zero")), ALBUMS)

    def test_the_core_seeds_from_one_and_shuffles(self):
        states = self.states["core-zero"]
        self.assertGreater(len(states), 10)
        self.assertEqual(states[:2], [1, 16807])
        self.assertEqual(len(set(states)), len(states))
        titles, _ = self.order["core-zero"]
        self.assertEqual(len(set(titles)), TRACKS)
        self.assertGreater(len(self.runs("core-zero")), ALBUMS)


if __name__ == "__main__":
    unittest.main(verbosity=2)
