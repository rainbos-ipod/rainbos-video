#!/usr/bin/env python3
"""End-to-end check of the core and the extension loader in rainbow-emu, on the Video 5G and 5.5G.

    python3 core/test_e2e.py

For each model whose stock file is here, builds the core (once as a developer build, once with a release's version)
and the hello extension, builds a firmware image with the core with tools/firmware_image.py, and boots it in
rainbow-emu (--model video5g or video) on 20-track testlib disks holding RainbOS/hello.txt. The runs:

- ext: hello, a second copy of hello, a copy with another ID that hooks the same site, a copy that hooks a site the
  core holds, a copy marked API major 2 and one marked with a newer minor, and two malformed copies, one cut short and
  one whose header claims 2^30 relocations. The load log gives each refusal's reason from the loader's fixed list.
- held: the same disk with Menu and Play held from reset, a safe start.
- bad: a copy of hello expecting another instruction at its site and a copy that hooks its site twice.
- plain: no extensions; usb: the same on USB power; stock: Apple's firmware; release: the core built with a release's
  version.
- again: the plain run's disk booted again, which keeps the first boot's logs as heap1.txt and load1.txt.

Each run but again opens Settings > About and saves it; the test compares the Version row and reads RainbOS/heap.txt
and RainbOS/load.txt back off each disk. Needs Apple's Firmware-13.6.3 and Firmware-25.6.3, which are not in this
repository, and built copies of rainbow-emu and testlib. paths.py finds them, through these variables:

    RAINBOW_VIDEO5G_STOCK  Firmware-13.6.3 (default ~/ipod-research/video/stock/x13/Firmware-13.6.3)
    RAINBOW_VIDEO_STOCK    Firmware-25.6.3 (default ~/ipod-research/video/stock/x25/Firmware-25.6.3)
    RAINBOW_EMU            rainbow-emu (default ../rainbow-emu/target/release/rainbow-emu beside this repository)
    RAINBOS_TOOLS          rainbos-tools (default ../rainbos-tools beside this repository)
    RAINBOW_TESTLIB        testlib (default testlib/target/release/testlib in rainbos-tools)

A model whose stock file is missing is skipped. Everything it writes goes under build/e2e.
"""

import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import unittest
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, EMU_MODEL, MODEL_5G, MODEL_55G, REPO, SDK, STOCK, TESTLIB, build_ext  # noqa: E402
from build import HOOKS  # noqa: E402
from build_ext import api_version  # noqa: E402

WORK = REPO / "build/e2e"
FIRMWARE_IMAGE = REPO / "tools/firmware_image.py"
HELLO = b"hello, player\n"
# Runs going at once; each takes a core for about half a minute.
PARALLEL = 6
# Choose English at the first-boot Language menu, then Settings, the fifth row of the main menu (1.3 moves a row about
# every five wheel positions, from the first), then About, Settings' first row; then run on past the core's first
# tick, which writes the logs, at about 10 s.
RUN = ("wait 3s\npress select\nwait 1s\nturn 21\nwait 500ms\npress select\nwait 1s\npress select\nwait 1500ms\n"
       "screenshot about.png\nwait 9s\n")
# Both start with the same 2 s, so that the screens they save can be compared.
HELD = "down menu\ndown play\nwait 2s\nup menu\nup play\n" + RUN
PLAIN = "wait 2s\n" + RUN
AGAIN = "wait 6s\n"
# The container: API major at 4 and minor at 6, hook count at 0x14, relocation count at 0x18, the ID at 0x1c, hooks
# of 36 bytes from 0x30, each with its site's name, its address at +24 and its expected instruction at +28.
API_MAJOR_AT = 4
API_MINOR_AT = 6
HOOKS_AT = 0x14
RELOCS_AT = 0x18
ID_AT = 0x1C
HEADER = 0x30
HOOK = 36
FIRST_HOOK_ADDRESS_AT = HEADER + 24
FIRST_HOOK_EXPECT_AT = HEADER + 28
API = "{}\\.{}".format(*api_version(SDK))
HELLO_VERSION = re.escape(json.loads((REPO / "extensions/hello/extension.json").read_text())["version"])
# A site the core hooks: About's version, and the instruction stock holds there.
CORE_SITE, CORE_SITE_STOCK = next((site, word) for site, word, stub, _ in HOOKS if stub == "hook_about_version")
# The About screen's Version row, rows 170 to 189 of the screen, left of the scroll bar: the SHA-256 of the pixels,
# each recorded from a run whose screenshot was checked by eye, the same on the 5G and the 5.5G. Only the hashes are
# kept. Stock reads 1.3; the core reads RainbOS and its version, "dev" when built without a release's version, or
# "safe" after a safe boot; hello replaces it with Hello.
VERSION_ROWS = range(170, 190)
VERSION_COLUMNS = 308
VERSION_ROW = {
    "stock": "74d5ee1451423b93ee5a3653aa4e0482d8bdb177ee634d9d2648f7cec374ea9a",
    "dev": "64c90fe06b2ddce60dc3caa2d50ebed1d822f5a2d99134dd60ca1fe94e148cb9",
    "release": "ba4691ccef9736f932c59d5294db177349c1e4a0bdac46dd99edab0aff2e32ec",
    "safe": "cea168ab6936db53962f25e7df42775dd478f9054f07cefca421ba01967b7466",
    "hello": "c90a64572418de5ee7e4419eb33026670cc877abb492995cf850b86d14cdb2d3",
}
RELEASE_VERSION = "0.1"


def run(*cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError(f"{' '.join(map(str, cmd))} failed:\n{r.stdout}{r.stderr}")
    return r.stdout


def png_pixels(png):
    """The rows of one of rainbow-emu's PNGs, greyscale or RGB, each as bytes."""
    at, idat, width, height, channels = 8, b"", 0, 0, 1
    while at < len(png):
        (n,) = struct.unpack_from(">I", png, at)
        kind, body = png[at + 4:at + 8], png[at + 8:at + 8 + n]
        if kind == b"IHDR":
            width, height = struct.unpack_from(">II", body)
            channels = 3 if body[9] == 2 else 1
        elif kind == b"IDAT":
            idat += body
        at += 12 + n
    raw = zlib.decompress(idat)
    row = width * channels + 1
    return [raw[y * row + 1:(y + 1) * row] for y in range(height)], channels


def version_row(png):
    """The SHA-256 of the About screen's Version row."""
    pixels, channels = png_pixels(png)
    return hashlib.sha256(b"".join(pixels[y][:VERSION_COLUMNS * channels] for y in VERSION_ROWS)).hexdigest()


def readable(disk, out):
    """A copy of a saved disk that testlib reads. The 5.5G's disk counts its MBR's blocks in 2048 bytes, and testlib
    reads them as 512; the FAT volume says its own sector size."""
    data = bytearray(disk.read_bytes())
    if data[0x1FE:0x200] == b"\x55\xaa":
        start = struct.unpack_from("<I", data, 0x1C6 + 16)[0]
        boot = data[start * 2048:start * 2048 + 512]
        if boot[0x52:0x57] == b"FAT32" and struct.unpack_from("<H", boot, 0x0B)[0] == 2048:
            for i in range(4):
                s, n = struct.unpack_from("<II", data, 0x1C6 + 16 * i)
                struct.pack_into("<II", data, 0x1C6 + 16 * i, s * 4, n * 4)
    out.write_bytes(data)
    return out


def cat(disk, path):
    """A file from a saved disk's volume, as text, or None."""
    r = subprocess.run([str(TESTLIB), "cat", str(readable(disk, disk.with_suffix(".512"))), path], capture_output=True)
    return r.stdout.decode() if r.returncode == 0 else None


def available_models():
    return [m for m in (MODEL_5G, MODEL_55G) if STOCK[m].exists()]


def firmware_image(stock, patch, out):
    run(sys.executable, FIRMWARE_IMAGE, "--stock", stock, "--patch", patch, "--out", out)
    return out


class Emulator:
    """Boots firmware images in rainbow-emu with scripts, several at once, and keeps what each run left."""

    def __init__(self, work):
        self.work = work
        self.logs = {}

    def boot(self, name, model, firmware, disk, script, power="battery", gdb=None):
        """Boots a firmware image on a disk; returns the saved disk. gdb, if given, is called with the process once
        it has started, for a script that waits for GDB."""
        (self.work / f"{name}.txt").write_text(script)
        out = self.work / name
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir()
        saved = self.work / f"{name}.img"
        saved.unlink(missing_ok=True)
        p = subprocess.Popen(
            [str(EMU), "--model", EMU_MODEL[model], "--firmware", str(firmware), "--disk", str(disk), "--quiet",
             "--power", power, "--script", str(self.work / f"{name}.txt"), "--out", str(out), "--save-disk",
             str(saved)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if gdb:
            try:
                gdb(p)
            except BaseException:
                p.kill()
                raise
        output = p.communicate()[0]
        log = out / "run.log"
        self.logs[name] = output + (log.read_text() if log.exists() else "")
        return saved


class CoreInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = available_models()
        for p in (EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see the docstring")
        if not cls.models:
            raise unittest.SkipTest("neither Firmware-13.6.3 nor Firmware-25.6.3 is here; see the docstring")
        WORK.mkdir(parents=True, exist_ok=True)
        cls.emu = Emulator(WORK)
        cls.disks, cls.builds = {}, {}
        jobs = []
        (WORK / "hello.txt").write_bytes(HELLO)
        for model in cls.models:
            stock, work = STOCK[model], WORK / model
            work.mkdir(exist_ok=True)
            cls.builds[model] = run(sys.executable, HERE / "build.py", "--stock", stock, "--out", work / "core")
            run(sys.executable, HERE / "build.py", "--stock", stock, "--version", RELEASE_VERSION, "--out",
                work / "release-core")
            run(sys.executable, *build_ext(model), "--stock", stock, "--out", work, REPO / "extensions/hello")
            area = firmware_image(stock, work / "core/rainbos-core.json", work / "area.bin")
            release_area = firmware_image(stock, work / "release-core/rainbos-core.json", work / "release-area.bin")
            hello = (work / "hello.rbx").read_bytes()
            stock_site = struct.unpack_from("<I", hello, FIRST_HOOK_EXPECT_AT)[0]
            api2 = bytearray(hello)
            struct.pack_into("<H", api2, API_MAJOR_AT, 2)
            newer = bytearray(hello)
            struct.pack_into("<H", newer, API_MINOR_AT, api_version(SDK)[1] + 1)
            other = bytearray(hello)
            other[ID_AT:ID_AT + 20] = b"other".ljust(20, b"\0")
            coresite = bytearray(other)
            coresite[HEADER:HEADER + 24] = b"about_version".ljust(24, b"\0")
            struct.pack_into("<II", coresite, FIRST_HOOK_ADDRESS_AT, CORE_SITE, CORE_SITE_STOCK)
            badsite = bytearray(hello)
            struct.pack_into("<I", badsite, FIRST_HOOK_EXPECT_AT, stock_site ^ 1)
            twice = bytearray(hello[:HEADER + HOOK] + hello[HEADER:])
            struct.pack_into("<I", twice, HOOKS_AT, 2)
            huge = bytearray(hello)
            struct.pack_into("<I", huge, RELOCS_AT, 1 << 30)
            containers = {"hello.rbx": hello, "hello2.rbx": hello, "api2.rbx": api2, "cut.rbx": hello[:len(hello) // 2],
                          "big.rbx": huge, "badsite.rbx": badsite, "twice.rbx": twice, "newer.rbx": newer,
                          "other.rbx": other, "coresite.rbx": coresite}
            for name, data in containers.items():
                (work / name).write_bytes(data)
            # testlib lists a folder by name, so the malformed copies come before hello and find its site free.
            disks = {"plain": (), "ext": ("big.rbx", "cut.rbx", "hello.rbx", "hello2.rbx", "api2.rbx", "newer.rbx",
                                          "other.rbx", "coresite.rbx"), "bad": ("badsite.rbx", "twice.rbx")}
            for d, names in disks.items():
                run(TESTLIB, "--tracks", 20, "--add", f"RainbOS/hello.txt={WORK / 'hello.txt'}",
                    *(a for n in names for a in ("--add", f"RainbOS/ext/{n}={work / n}")), "--out", work / f"{d}.img")
            cls.stock_site = stock_site
            cls.hello_site = "{} at {:#x}".format(hello[HEADER:HEADER + 24].rstrip(b"\0").decode(),
                                                  struct.unpack_from("<I", hello, FIRST_HOOK_ADDRESS_AT)[0])
            for name, script, power, disk, firmware in (
                    ("held", HELD, "battery", "ext", area), ("ext", PLAIN, "battery", "ext", area),
                    ("bad", PLAIN, "battery", "bad", area), ("plain", PLAIN, "battery", "plain", area),
                    ("usb", PLAIN, "usb", "plain", area), ("stock", PLAIN, "battery", "plain", stock),
                    ("release", PLAIN, "battery", "plain", release_area)):
                jobs.append((model, name, script, power, work / f"{disk}.img", firmware))

        def boot(job):
            model, name, script, power, disk, firmware = job
            cls.disks[model, name] = cls.emu.boot(f"{model}-{name}", model, firmware, disk, script, power)

        with ThreadPoolExecutor(PARALLEL) as pool:
            list(pool.map(boot, jobs))
            list(pool.map(boot, [(m, "again", AGAIN, "battery", cls.disks[m, "plain"], WORK / m / "area.bin")
                                 for m in cls.models]))

    def file(self, model, name, path):
        text = cat(self.disks[model, name], f"RainbOS/{path}")
        self.assertIsNotNone(text, f"no RainbOS/{path} on the {model} {name} disk\n{self.emu.logs[f'{model}-{name}']}")
        return text

    def about(self, model, name):
        return version_row((WORK / f"{model}-{name}" / "about.png").read_bytes())

    def test_all_runs_finish_their_scripts(self):
        for name, log in self.emu.logs.items():
            self.assertIn("end of script", log, name)

    def test_one_core_serves_both_models(self):
        patches = [json.loads((WORK / m / "core/rainbos-core.json").read_text()) for m in self.models]
        for p in patches:
            p.pop("stock_sha256")
        self.assertTrue(all(p == patches[0] for p in patches))

    def test_the_safe_boot_check_sees_menu_and_play_only_when_held(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertIn("safe boot: held (buttons 0x18", self.file(model, "held", "heap.txt"))
                self.assertIn("safe boot: not held (buttons 0x0, wheel 0x0, driver 0x0,", self.file(model, "plain", "heap.txt"))

    def test_a_steady_hold_from_reset_reaches_the_check_through_the_wheel(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertIn("safe boot: held (buttons 0x18, wheel 0x18, driver 0x0,", self.file(model, "held", "heap.txt"))

    def test_holding_menu_and_play_boots_with_no_extension_loaded(self):
        for model in self.models:
            with self.subTest(model=model):
                load = self.file(model, "held", "load.txt")
                self.assertIn("safe boot: held, no extensions loaded", load)
                self.assertNotIn("load ", load)
                self.assertEqual(self.about(model, "held"), VERSION_ROW["safe"])

    def test_the_heap_report_reads_the_hello_file_and_samples_the_heap(self):
        for model in self.models:
            with self.subTest(model=model):
                report = self.file(model, "plain", "heap.txt")
                self.assertIn(f'read RainbOS\\hello.txt: {len(HELLO)} bytes "hello, player."', report)
                self.assertIn("power: battery", report)
                self.assertRegex(report, r"(?m)^core: image=\d+ bss=\d+ at=0x736000 ")
                events = re.findall(r"(?m)^event=(\w+) ms=\d+ free=(\d+) used=(\d+) ", report)
                self.assertEqual([e for e, *_ in events][:3], ["boot", "import", "tick"])
                # Byte counts of the heap of a 32 MiB player, which the library's import fills.
                for _, free, used in events:
                    self.assertLess(int(free) + int(used), 32 << 20)
                self.assertGreater(int(events[2][2]), int(events[0][2]))

    def test_nothing_is_written_on_external_power(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertIsNone(cat(self.disks[model, "usb"], "RainbOS/heap.txt"))

    def test_the_about_screen_shows_rainbos_and_the_cores_version(self):
        for model in self.models:
            with self.subTest(model=model):
                self.assertEqual(self.about(model, "stock"), VERSION_ROW["stock"])
                self.assertEqual(self.about(model, "plain"), VERSION_ROW["dev"])
                self.assertEqual(self.about(model, "release"), VERSION_ROW["release"])

    def test_the_extension_loads_and_its_hook_shows_hello_on_the_about_screen(self):
        for model in self.models:
            with self.subTest(model=model):
                load = self.file(model, "ext", "load.txt")
                self.assertRegex(load, rf"(?im)^load hello2?\.rbx version {HELLO_VERSION}: API {API}, 1 hook, \d+ bytes at "
                                       r"0x1[0-9a-f]+$")
                self.assertIn(f"hook {self.hello_site}", load)
                self.assertIn("hello: registered function 0x1400", load)
                self.assertIn("hello: the About screen's version reads Hello", load)
                self.assertEqual(self.about(model, "ext"), VERSION_ROW["hello"])

    def test_every_bad_container_is_refused_with_its_reason(self):
        for model in self.models:
            with self.subTest(model=model):
                load = self.file(model, "ext", "load.txt")
                self.assertRegex(load, r"(?im)^refuse big\.rbx: damaged: its header gives sizes the loader does not accept$")
                self.assertRegex(load, r"(?im)^refuse cut\.rbx: damaged: the file is shorter than its header says, \d+ bytes$")
                self.assertRegex(load, r"(?im)^refuse hello2\.rbx: duplicate: hello is loaded from hello\.rbx$")
                self.assertRegex(load, rf"(?im)^refuse api2\.rbx: api: built for API 2\.\d+, the core has {API}$")
                self.assertRegex(load, rf"(?im)^refuse newer\.rbx: api: built for API 1\.\d+, the core has {API}$")
                self.assertRegex(load, rf"(?im)^refuse other\.rbx: taken: {self.hello_site} is taken by hello\.rbx$")
                self.assertRegex(load, rf"(?im)^refuse coresite\.rbx: taken: about_version at {CORE_SITE:#x} is taken by "
                                       r"the core$")

    def test_an_extension_whose_site_holds_another_instruction_is_refused(self):
        for model in self.models:
            with self.subTest(model=model):
                load = self.file(model, "bad", "load.txt")
                self.assertRegex(load, rf"(?im)^refuse badsite\.rbx: differs: {self.hello_site} holds "
                                       rf"{self.stock_site:#x}, not {self.stock_site ^ 1:#x}$")
                self.assertRegex(load, rf"(?im)^refuse twice\.rbx: damaged: two hooks at {self.hello_site}$")
                self.assertEqual(self.about(model, "bad"), VERSION_ROW["dev"])

    def test_the_next_boot_keeps_the_last_boots_logs(self):
        for model in self.models:
            with self.subTest(model=model):
                first = self.file(model, "plain", "heap.txt")
                self.assertEqual(self.file(model, "again", "heap1.txt"), first)
                self.assertEqual(self.file(model, "again", "load1.txt"), self.file(model, "plain", "load.txt"))
                # The new report replaces the old one whole: a shorter file keeps none of the old one's bytes.
                again = self.file(model, "again", "heap.txt")
                self.assertNotIn("event=tick", again)
                self.assertTrue(again.endswith("\n"))


if __name__ == "__main__":
    unittest.main()
