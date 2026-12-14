#!/usr/bin/env python3
"""The Now Playing list fix in rainbow-emu on the Video 5G (ticket 0242).

    python3 core/test_now_playing_list.py

Builds the core and two firmware images, stock 1.3 and the core, and boots each on libraries of one-second songs:

- shuffle: 5,000 tracks, Shuffle Songs from the main menu. The test reads Apple's free heap, the word at
  0x10870154, on the main menu and 4 s into the shuffled list: the fix leaves out two of the list's five order caches
  of 4 bytes a track, so it should cost 20 bytes a track less, as on the 4G.
- songs: 1,000 tracks, Music > Songs from the first song, then Next three times and Previous once. Songs play in a
  fixed order, so the core must show what stock shows: the test compares Now Playing's position ("n of N") and title
  rows screen by screen.

The patches are the same bytes on the 5G and the 5.5G (test_e2e.py checks that), so the runs use the 5G alone. Needs
what test_e2e.py needs. Everything it writes goes under build/now-playing-list.
"""

import hashlib
import re
import sys
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, REPO, STOCK, TESTLIB  # noqa: E402
from test_e2e import Emulator, firmware_image, png_pixels, run  # noqa: E402

WORK = REPO / "build/now-playing-list"
STOCK_5G = STOCK[MODEL_5G]
FREE_HEAP = 0x10870154
SHUFFLE_TRACKS = 5000
SONGS_TRACKS = 1000
# Now Playing's position and title rows.
SCREEN_ROWS = (*range(36, 56), *range(75, 95))
# A library of 5,000 tracks reaches the first-boot Language menu after about 15 s in rainbow-emu.
BOOT = f"probe-define free {FREE_HEAP:#x} w32\nwait 20s\npress select\nwait 2s\n"
SHUFFLE = (BOOT + "turn 26\nwait 1s\nprobe free\nscreenshot main.png\npress select\nwait 4s\nprobe free\n"
           "screenshot np.png\n")
SONGS = (BOOT + "press select\nwait 1s\nturn 16\nwait 500ms\npress select\nwait 1s\npress select\nwait 500ms\n"
         "screenshot s0.png\n" + "".join(f"press next\nwait 200ms\nscreenshot s{i}.png\n" for i in (1, 2, 3))
         + "press previous\nwait 200ms\nscreenshot s4.png\n")


def rows(png):
    pixels, _ = png_pixels(png.read_bytes())
    return hashlib.sha256(b"".join(pixels[y] for y in SCREEN_ROWS)).hexdigest()


class NowPlayingListInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for p in (STOCK_5G, EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see test_e2e.py's docstring")
        WORK.mkdir(parents=True, exist_ok=True)
        run(sys.executable, HERE / "build.py", "--stock", STOCK_5G, "--out", WORK / "core")
        firmware = {"stock": STOCK_5G,
                    "core": firmware_image(STOCK_5G, WORK / "core/rainbos-core.json", WORK / "core.bin")}
        libraries = {}
        for n in (SHUFFLE_TRACKS, SONGS_TRACKS):
            libraries[n] = WORK / f"lib{n}.img"
            run(TESTLIB, "--tracks", n, "--audio", "--out", libraries[n])
        jobs = [(f"{fw}-{kind}", fw, n, script) for fw in firmware
                for kind, n, script in (("shuffle", SHUFFLE_TRACKS, SHUFFLE), ("songs", SONGS_TRACKS, SONGS))]
        cls.emu = Emulator(WORK)
        with ThreadPoolExecutor(len(jobs)) as pool:
            list(pool.map(lambda j: cls.emu.boot(j[0], MODEL_5G, firmware[j[1]], libraries[j[2]], j[3]), jobs))

    def free(self, name):
        return [int(v) for v in re.findall(r"probe free 0x10870154 = 0x[0-9a-f]+ \((\d+)\)", self.emu.logs[name])]

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)

    def test_shuffle_songs_costs_20_bytes_a_track_less(self):
        used = {}
        for fw in ("stock", "core"):
            before, after = self.free(f"{fw}-shuffle")
            used[fw] = before - after
            self.assertGreater(used[fw], 0, fw)
        self.assertAlmostEqual((used["stock"] - used["core"]) / SHUFFLE_TRACKS, 20, delta=1)

    def test_songs_show_the_same_positions_and_titles_as_on_stock(self):
        screens = {fw: [rows(WORK / f"{fw}-songs/s{i}.png") for i in range(5)] for fw in ("stock", "core")}
        self.assertEqual(len(set(screens["stock"][:4])), 4)
        self.assertEqual(screens["stock"][4], screens["stock"][2])
        self.assertEqual(screens["core"], screens["stock"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
