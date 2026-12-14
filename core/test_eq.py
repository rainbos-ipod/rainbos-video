#!/usr/bin/env python3
"""The EQ pre-cut and the fast EQ in rainbow-emu on the Video 5G, recorded at the I2S output (ticket 0242).

    python3 core/test_eq.py

Builds the core and three firmware images: stock 1.3, the core, and the core without the fast EQ's three writes, so
that Apple's EQ runs with the pre-cut. It boots them on testlib disks whose songs are 100 Hz, 1 kHz and 10 kHz sines
at -6 dBFS. Each run chooses Off or R & B in Settings > EQ, plays the first song and records 4 s of what the I2S
output plays. The test checks that R & B clips the 100 Hz song on stock and not with the core; that the core lowers
R & B by the same cut at every tone, the preset's peak gain; that with EQ off the core plays what stock plays, sample
for sample; and that the fast EQ plays what Apple's EQ plays under the same preset, sample for sample. The patches
are the same bytes on the 5G and the 5.5G (test_e2e.py checks that), so the runs use the 5G alone. Needs what
test_e2e.py needs. Everything it writes goes under build/eq.
"""

import json
import math
import struct
import sys
import unittest
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, REPO, STOCK, TESTLIB  # noqa: E402
from build import FAST_EQ_OFFSETS  # noqa: E402
from test_e2e import Emulator, cat, firmware_image, run  # noqa: E402

WORK = REPO / "build/eq"
STOCK_5G = STOCK[MODEL_5G]
TONES = (100, 1000, 10000)
FULL_SCALE = (-32768, 32767)
# Settings > EQ: row 0 Off, then Apple's 22 presets; R & B is the sixteenth.
OFF, RNB = 0, 16
# R & B on 1.3 gives a 100 Hz tone about +7.2 dB, a 1 kHz tone -1.1 dB and a 10 kHz tone +3.5 dB (measured by this
# test on stock). The core lowers it by the software stages' peak gain and up to 0.2 dB more: 7.5 dB in these runs.
RNB_PEAK_DB = (7.2, 7.8)

# Choose English, then Settings, the main menu's fifth row, and EQ, Settings' ninth. Given one at a time, 100 ms
# apart, 1.3 moves a row every four wheel positions, read off the screen after each position in a run of the same
# steps; given in bursts, the count per row varied.
SETTINGS = "wait 5s\npress select\nwait 1s\nturn 21\nwait 500ms\npress select\nwait 1s\n"
STEP = "turn 1\nwait 100ms\n"
ROW = STEP * 4
TO_EQ = ROW * 8
TO_ROW = {OFF: "", RNB: ROW * RNB}
# Back to the main menu and up to its first row, then Music > Songs, Music's fourth row, and the first song.
PLAY = ("press menu\nwait 1s\npress menu\nwait 1s\nturn -30\nwait 500ms\npress select\nwait 1s\n" + ROW * 3
        + "press select\nwait 1s\nscreenshot songs.png\nrecord out.wav\npress select\nwait 4s\nrecord-stop\n"
        "screenshot np.png\n")


def eq_script(row):
    return (SETTINGS + TO_EQ + "press select\nwait 1s\n" + TO_ROW[row] + "screenshot eq.png\npress select\nwait 1s\n"
            + PLAY)


def frames(path):
    with wave.open(str(path)) as w:
        n = w.getnframes()
        s = struct.unpack(f"<{2 * n}h", w.readframes(n))
    return list(zip(s[0::2], s[1::2]))


def audio(fr):
    """The recording from its first sound on."""
    start = next((i for i, f in enumerate(fr) if f != (0, 0)), len(fr))
    return fr[start:]


def songs(fr, gap=64):
    """The songs in a recording: its stretches of sound split at silences of `gap` frames, less Select's click and
    any other stretch under a quarter of a second."""
    out, cur, zeros = [], [], 0
    for f in fr:
        if f == (0, 0):
            zeros += 1
            continue
        if zeros >= gap and cur:
            out.append(cur)
            cur = []
        zeros = 0
        cur.append(f)
    if cur:
        out.append(cur)
    return [s for s in out if len(s) > 44100 // 4]


def level_db(fr):
    """RMS of the left channel over 0.1 s to 0.9 s of the first song, in dB of full scale."""
    seg = [f[0] for f in audio(fr)[4410:39690]]
    return 20 * math.log10(math.sqrt(sum(x * x for x in seg) / len(seg)) / 32768)


def clipped(fr):
    return sum(1 for f in fr for x in f if x in FULL_SCALE)


class EqInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for p in (STOCK_5G, EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see test_e2e.py's docstring")
        WORK.mkdir(parents=True, exist_ok=True)
        run(sys.executable, HERE / "build.py", "--stock", STOCK_5G, "--out", WORK / "core")
        patch = json.loads((WORK / "core/rainbos-core.json").read_text())
        apple_eq = dict(patch, writes=[w for w in patch["writes"] if int(w["offset"], 16) not in FAST_EQ_OFFSETS])
        (WORK / "apple-eq.json").write_text(json.dumps(apple_eq))
        firmware = {"stock": STOCK_5G,
                    "core": firmware_image(STOCK_5G, WORK / "core/rainbos-core.json", WORK / "core.bin"),
                    "apple-eq": firmware_image(STOCK_5G, WORK / "apple-eq.json", WORK / "apple-eq.bin")}
        for hz in TONES:
            run(TESTLIB, "--tracks", 5, "--tone", hz, "--out", WORK / f"tone{hz}.img")
        jobs = [("stock", OFF, 100), ("core", OFF, 100)]
        jobs += [(fw, RNB, hz) for fw in firmware for hz in TONES]
        cls.emu = Emulator(WORK)

        def record(job):
            fw, row, hz = job
            name = f"{fw}-{row}-{hz}"
            disk = cls.emu.boot(name, MODEL_5G, firmware[fw], WORK / f"tone{hz}.img", eq_script(row))
            wav = WORK / name / "out.wav"
            if not wav.exists():
                raise AssertionError(f"{name} recorded nothing:\n{cls.emu.logs[name]}")
            return job, (frames(wav), disk)

        with ThreadPoolExecutor(len(jobs)) as pool:
            done = dict(pool.map(record, jobs))
        cls.wav = {job: fr for job, (fr, _) in done.items()}
        cls.disks = {job: disk for job, (_, disk) in done.items()}

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)

    def test_a_loud_track_clips_under_r_and_b_on_stock_and_not_with_the_core(self):
        self.assertGreater(clipped(self.wav["stock", RNB, 100]), 10_000)
        self.assertEqual(clipped(self.wav["core", RNB, 100]), 0)

    def test_the_core_lowers_r_and_b_by_its_peak_at_every_tone(self):
        # Stock does not clip at 1 kHz and 10 kHz, where R & B cuts or leaves the tone.
        cuts = []
        for hz in (1000, 10000):
            self.assertEqual(clipped(self.wav["stock", RNB, hz]), 0, hz)
            cuts.append(level_db(self.wav["stock", RNB, hz]) - level_db(self.wav["core", RNB, hz]))
        self.assertAlmostEqual(cuts[0], cuts[1], delta=0.05)
        self.assertGreaterEqual(cuts[0], RNB_PEAK_DB[0])
        self.assertLessEqual(cuts[0], RNB_PEAK_DB[1])
        # At 100 Hz the core's level is R & B's boost less the cut: at most the input's.
        self.assertLessEqual(level_db(self.wav["core", RNB, 100]), level_db(self.wav["core", OFF, 100]) + 0.02)

    def test_with_eq_off_the_core_plays_what_stock_plays(self):
        # Song by song: Select's click comes first, and the songs start a few frames later or sooner after it as the
        # core's hooks on the way change the time the code takes (ticket 0243's audio stage hook among them).
        stock, core = songs(self.wav["stock", OFF, 100]), songs(self.wav["core", OFF, 100])
        self.assertTrue(stock)
        self.assertEqual(len(core), len(stock))
        compared = 0
        for i, (a, b) in enumerate(zip(core, stock)):
            n = min(len(a), len(b))
            self.assertTrue(a[:n] == b[:n], f"song {i + 1} differs")
            compared += n
        self.assertGreater(compared, 44100 * 3)

    def test_the_fast_eq_plays_what_apples_eq_plays(self):
        for hz in TONES:
            fast, apple = audio(self.wav["core", RNB, hz]), audio(self.wav["apple-eq", RNB, hz])
            n = min(len(fast), len(apple))
            self.assertGreater(n, 44100 * 3, hz)
            self.assertTrue(fast[:n] == apple[:n], f"the {hz} Hz song differs")

    def test_the_fast_eq_runs_from_fast_ram(self):
        load = cat(self.disks["core", RNB, 100], "RainbOS/load.txt")
        self.assertIsNotNone(load)
        self.assertNotIn("eq: fast RAM", load)
        self.assertIn("eq: fast RAM", cat(self.disks["apple-eq", RNB, 100], "RainbOS/load.txt"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
