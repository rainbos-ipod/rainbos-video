#!/usr/bin/env python3
"""Lists, Options and replaced resources from an extension, in rainbow-emu on the Video 5G and 5.5G (ticket 0244).

    python3 core/test_lists.py

Builds the core and research/0244-list-test, which adds "List Test" to Music after Audiobooks: a six-row list whose
last row opens a two-row list and whose other rows toggle a mark with redraw_row; an option on every held row that
opens the two-row list; and 'Str ' 0x5f7e, the main menu's Music, replaced with "Musik". The extension keeps what
happens in RainbOS/listtest.txt. On testlib's 100-track disk the run:

- opens List Test, marks row 0, goes to the last row and opens the inner list, whose choice closes it with
  close_list, back to the outer list with its last row still highlighted; then Menu back to Music.
- opens a browse list (the wheel lands on Albums), holds Select on a row: Options opens with the option; it opens
  the inner list over Options; Menu goes back to Options and then to the browse list with the held row highlighted.

A stock run gives the main menu to compare. Needs what test_e2e.py needs. Everything it writes goes under
build/lists.
"""

import sys
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, MODEL_55G, REPO, STOCK, TESTLIB, build_ext  # noqa: E402
from test_e2e import Emulator, cat, firmware_image, png_pixels, run  # noqa: E402

WORK = REPO / "build/lists"
EXTENSION = REPO / "research/0244-list-test"
# Choose English, then Music.
BOOT = "wait 6s\npress select\nwait 2s\nscreenshot main.png\npress select\nwait 2s\n"
LISTS = ("turn 37\nwait 1s\nscreenshot music.png\npress select\nwait 2s\nscreenshot outer.png\n"
         "press select\nwait 2s\nscreenshot marked.png\nturn 40\nwait 1s\nscreenshot last.png\n"
         "press select\nwait 2s\nscreenshot inner.png\npress select\nwait 2s\nscreenshot closed.png\n"
         "press menu\nwait 2s\nscreenshot back.png\n"
         "turn -40\nwait 1s\nturn 9\nwait 1s\npress select\nwait 2s\nturn 9\nwait 1s\nscreenshot browse.png\n"
         "hold select 1500ms\nwait 2s\nscreenshot options.png\npress select\nwait 2s\nscreenshot optinner.png\n"
         "press menu\nwait 2s\nscreenshot options2.png\npress menu\nwait 2s\nscreenshot browse2.png\n")
STOCK_RUN = "wait 6s\npress select\nwait 2s\nscreenshot main.png\n"
# Rows of 24 pixels under a title of 24.
TITLE = range(0, 24)


def highlighted(png):
    """The highlighted row of a list screen, from the highlight's blue at the left edge, or None."""
    pixels, channels = png_pixels(png.read_bytes())
    blue = [y for y in range(240) if pixels[y][5 * channels + 2] > 200 and pixels[y][5 * channels] < 100]
    return (blue[0] - 24) // 24 if blue else None


def rows_changed(a, b):
    """The screen rows (0 the title) in which two screenshots differ."""
    pa, _ = png_pixels(a.read_bytes())
    pb, _ = png_pixels(b.read_bytes())
    return sorted({y // 24 for y in range(240) if pa[y] != pb[y]})


def available_models():
    return [m for m in (MODEL_5G, MODEL_55G) if STOCK[m].exists()]


class ListsInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = available_models()
        for p in (EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see test_e2e.py's docstring")
        if not cls.models:
            raise unittest.SkipTest("neither Firmware-13.6.3 nor Firmware-25.6.3 is here; see test_e2e.py")
        WORK.mkdir(parents=True, exist_ok=True)
        cls.emu = Emulator(WORK)
        jobs = []
        for model in cls.models:
            stock, work = STOCK[model], WORK / model
            work.mkdir(exist_ok=True)
            run(sys.executable, HERE / "build.py", "--stock", stock, "--out", work / "core")
            run(sys.executable, *build_ext(model), "--stock", stock, "--out", work, EXTENSION)
            area = firmware_image(stock, work / "core/rainbos-core.json", work / "area.bin")
            run(TESTLIB, "--tracks", 100, "--add", f"RainbOS/ext/listtest.rbx={work / 'listtest.rbx'}",
                "--out", work / "lists.img")
            run(TESTLIB, "--tracks", 100, "--out", work / "plain.img")
            jobs += [(model, "lists", area, work / "lists.img", BOOT + LISTS),
                     (model, "stock", stock, work / "plain.img", STOCK_RUN)]
        cls.disks = {}

        def boot(job):
            model, name, firmware, disk, script = job
            cls.disks[model, name] = cls.emu.boot(f"{model}-{name}", model, firmware, disk, script)

        with ThreadPoolExecutor(len(jobs)) as pool:
            list(pool.map(boot, jobs))
        cls.trail = {m: cat(cls.disks[m, "lists"], "RainbOS/listtest.txt") for m in cls.models}
        for d in cls.disks.values():
            d.unlink(missing_ok=True)
            d.with_suffix(".512").unlink(missing_ok=True)

    def shot(self, model, name, run="lists"):
        return WORK / f"{model}-{run}" / name

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)

    def test_the_extension_does_everything_in_order(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertEqual(self.trail[model], "listtest: opened\nlisttest: marked 0\nlisttest: inner opened\n"
                                                    "listtest: inner chose 0\nlisttest: inner closed\n"
                                                    "listtest: outer closed\nlisttest: option chosen\n"
                                                    "listtest: inner closed\n")

    def test_a_list_opens_from_its_menu_item_and_redraws_a_row(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertEqual(highlighted(self.shot(model, "music.png")), 8)
                self.assertIn(0, rows_changed(self.shot(model, "music.png"), self.shot(model, "outer.png")))
                self.assertEqual(highlighted(self.shot(model, "outer.png")), 0)
                self.assertEqual(rows_changed(self.shot(model, "outer.png"), self.shot(model, "marked.png")), [1])

    def test_a_list_closed_from_its_choice_shows_the_list_under_it_with_its_highlight(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertEqual(highlighted(self.shot(model, "last.png")), 5)
                self.assertEqual(highlighted(self.shot(model, "inner.png")), 0)
                self.assertFalse(rows_changed(self.shot(model, "last.png"), self.shot(model, "closed.png")))
                self.assertFalse(rows_changed(self.shot(model, "music.png"), self.shot(model, "back.png")))

    def test_holding_select_opens_options_and_menu_comes_back_through_it(self):
        for model in self.models:
            with self.subTest(model=model):
                options, inner = self.shot(model, "options.png"), self.shot(model, "optinner.png")
                self.assertEqual(highlighted(options), 0)
                self.assertTrue(rows_changed(options, inner))
                self.assertFalse(rows_changed(inner, self.shot(model, "inner.png")))
                self.assertFalse(rows_changed(options, self.shot(model, "options2.png")))
                self.assertFalse(rows_changed(self.shot(model, "browse.png"), self.shot(model, "browse2.png")))

    def test_a_replaced_string_shows_in_its_place(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertEqual(rows_changed(self.shot(model, "main.png", "stock"), self.shot(model, "main.png")),
                                 [1])


if __name__ == "__main__":
    unittest.main(verbosity=2)
