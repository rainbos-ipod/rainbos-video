#!/usr/bin/env python3
"""End-to-end check of the crash screen, the crash report and the skipped extension in rainbow-emu, on the Video.

    python3 core/test_crash.py

Builds the core, hello and research/0241-crash-test, an extension that crashes the player the way
RainbOS\\crash-test.txt says, and a firmware image with the core. Then it boots 20-track testlib disks holding both
extensions:

- undef, data, init, core: each crashes the 5G one way: an undefined instruction in the extension on the CPU 8 s
  after reset, a data abort there, an undefined instruction as the extension loads, and one in Apple's code. Each
  reads the crash screen's text off the screenshot with the screen's own font, reads the record from SDRAM over GDB,
  and presses Select, which must restart the player. undef-55 does the first on the 5.5G.
- undef-next, core-next: rainbow-emu ends a run at a reset, so each boots the disk its crash run left with the record
  put back in SDRAM over GDB before the first instruction, as a warm reset leaves it. Each checks RainbOS\\crash.txt,
  RainbOS\\skip.txt and RainbOS\\load.txt.
- changed: a disk with undef-next's skip.txt and a crash-test.rbx built with another version, which loads.

Needs what core/test_e2e.py needs, found the same way by core/paths.py. Everything it writes goes under build/crash.
"""

import re
import shutil
import socket
import struct
import sys
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import EMU, MODEL_5G, MODEL_55G, REPO, STOCK, TESTLIB, build_ext  # noqa: E402
from test_e2e import PARALLEL, Emulator, cat, firmware_image, png_pixels, run  # noqa: E402
from toolchain import symbols  # noqa: E402

WORK = REPO / "build/crash"
CRASH_TEST = REPO / "research/0241-crash-test"
RECORD = struct.Struct("<6I16I4I2I32s3I32I")
RECORD_MAGIC = 0x52434252
FOUND = ["none", "pc", "lr", "stack"]
UNDEFINED, DATA = 1, 4
CPU = 0x55
# The instruction of 1.3's event loop the crash test's core mode makes undefined.
APPLE_SITE = 0x151744
SKIPPED = "refuse crash-test.rbx: crashed: it crashed the player"
# The crash screen: 15 lines of 26 characters, each glyph pixel 2 by 2, 8 glyph rows a line and 6 glyph columns a
# character from 2 in.
SCALE = 2


def font():
    """The crash screen's glyphs, from crashfont.inc, as {7 rows of 5 bits: character}."""
    text = (HERE / "crashfont.inc").read_text()
    chars = re.search(r'GLYPH_CHARS\[\] = "(.*)";', text).group(1).encode().decode("unicode_escape")
    rows = [tuple(int(b, 16) for b in m.split(", ")) for m in re.findall(r"\{(0x[^}]*)\}", text)]
    return dict(zip(rows, chars))


GLYPHS = font()


def screen_text(png):
    """The crash screen's lines, read back with its font. A cell matching no glyph reads as `~`."""
    pixels, channels = png_pixels(png)
    lines = []
    for line in range(15):
        chars = ""
        for c in range(26):
            cell = tuple(sum(16 >> b for b in range(5)
                             if pixels[(line * 8 + y) * SCALE][((2 + c * 6 + b) * SCALE) * channels] < 128)
                         for y in range(7))
            chars += GLYPHS.get(cell, "~")
        lines.append(chars.rstrip())
    while lines and not lines[-1]:
        lines.pop()
    return lines


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Gdb:
    """Just enough of GDB's remote protocol to read and write memory and detach."""

    def __init__(self, port, process):
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port))
                break
            except OSError:
                if process.poll() is not None:
                    raise AssertionError(f"rainbow-emu ended before it waited for GDB on port {port}")
                time.sleep(0.1)
        self.buf = b""

    def packet(self, body):
        self.sock.sendall(b"$%s#%02x" % (body, sum(body) & 0xFF))
        while not re.search(rb"\$[^#]*#..", self.buf):
            data = self.sock.recv(65536)
            if not data:
                raise AssertionError("GDB server closed the connection")
            self.buf += data
        m = re.search(rb"\$([^#]*)#..", self.buf)
        self.buf = self.buf[m.end():]
        self.sock.sendall(b"+")
        return self.unescape(m.group(1))

    @staticmethod
    def unescape(data):
        """Undoes the run-length encoding: c*n repeats c n - 29 more times."""
        out, i = bytearray(), 0
        while i < len(data):
            if data[i:i + 1] == b"*":
                out += out[-1:] * (data[i + 1] - 29)
                i += 2
            else:
                out.append(data[i])
                i += 1
        return bytes(out)

    def read(self, addr, n):
        return bytes.fromhex(self.packet(b"m%x,%x" % (addr, n)).decode())

    def write(self, addr, data):
        assert self.packet(b"M%x,%x:%s" % (addr, len(data), data.hex().encode())) == b"OK"

    def detach(self):
        self.packet(b"D")
        self.sock.close()


def parse(raw):
    f = RECORD.unpack(raw[:RECORD.size])
    return {"magic": f[0], "bytes": f[1], "kind": f[3], "core": f[4], "r": f[6:22], "cpsr": f[22],
            "found": FOUND[f[23]], "offset": f[25], "file_bytes": f[26],
            "file": f[28].split(b"\0")[0].decode(), "stack_at": f[30], "stack_words": f[31]}


class CrashInEmulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for p in (STOCK[MODEL_5G], EMU, TESTLIB):
            if not p.exists():
                raise unittest.SkipTest(f"{p} is missing; see core/test_e2e.py")
        WORK.mkdir(parents=True, exist_ok=True)
        cls.emu = Emulator(WORK)
        cls.models = [m for m in (MODEL_5G, MODEL_55G) if STOCK[m].exists()]
        cls.areas = {}
        for model in cls.models:
            out = WORK / model
            run(sys.executable, HERE / "build.py", "--stock", STOCK[model], "--out", out / "core")
            cls.areas[model] = firmware_image(STOCK[model], out / "core/rainbos-core.json", out / "area.bin")
        syms = symbols(WORK / MODEL_5G / "core/core.elf")
        cls.sdram_record = 0x10000000 | syms["sdram_record"]
        for ext in (CRASH_TEST, REPO / "extensions/hello"):
            run(sys.executable, *build_ext(MODEL_5G), "--stock", STOCK[MODEL_5G], "--out", WORK, ext)
        changed = WORK / "changed-src"
        shutil.rmtree(changed, ignore_errors=True)
        shutil.copytree(CRASH_TEST, changed)
        (changed / "extension.json").write_text((changed / "extension.json").read_text().replace('"1.0"', '"1.1"'))
        (WORK / "changed").mkdir(exist_ok=True)
        run(sys.executable, *build_ext(MODEL_5G), "--stock", STOCK[MODEL_5G], "--out", WORK / "changed", changed)

        cls.records, cls.texts = {}, {}
        crashes = {"undef": (MODEL_5G, "wait 10s\n"), "data": (MODEL_5G, "wait 10s\n"),
                   "init": (MODEL_5G, "wait 3s\n"), "core": (MODEL_5G, "wait 3s\n")}
        if MODEL_55G in cls.models:
            crashes["undef-55"] = (MODEL_55G, "wait 10s\n")

        def crash(name):
            model, wait = crashes[name]
            mode = name.split("-")[0]
            disk = cls.disk(name, WORK / "crash-test.rbx", mode)
            cls.boot(name, model, disk, wait + "screenshot crash.png\nGDB\npress select\nwait 1s\n", cls.read_record)

        def next_boot(name):
            def put_back(gdb, _):
                gdb.write(cls.sdram_record, cls.records[name])
            cls.boot(f"{name}-next", MODEL_5G, WORK / f"{name}.img", "GDB\nwait 8s\n", put_back)

        with ThreadPoolExecutor(PARALLEL) as pool:
            list(pool.map(crash, crashes))
            list(pool.map(next_boot, ["undef", "core"]))
        skip = WORK / "skip.txt"
        skip.write_text(cat(WORK / "undef-next.img", "RainbOS/skip.txt") or "")
        disk = cls.disk("changed", WORK / "changed/crash-test.rbx", None, "--add", f"RainbOS/skip.txt={skip}")
        cls.boot("changed", MODEL_5G, disk, "wait 8s\n", None)

    @classmethod
    def disk(cls, name, rbx, mode, *more):
        args = ["--tracks", 20, "--add", f"RainbOS/ext/crash-test.rbx={rbx}", "--add",
                f"RainbOS/ext/hello.rbx={WORK / 'hello.rbx'}", *more]
        if mode:
            (WORK / f"mode-{mode}.txt").write_text(mode + "\n")
            args += ["--add", f"RainbOS/crash-test.txt={WORK / f'mode-{mode}.txt'}"]
        out = WORK / f"disk-{name}.img"
        run(TESTLIB, *args, "--out", out)
        return out

    @classmethod
    def boot(cls, name, model, disk, script, at_gdb):
        """Boots the model's image on a disk; where the script says GDB, waits for GDB and calls at_gdb(gdb, name)."""
        port = free_port()

        def gdb(process):
            g = Gdb(port, process)
            at_gdb(g, name)
            g.detach()
        cls.emu.boot(name, model, cls.areas[model], disk, script.replace("GDB", f"gdb {port}"),
                     gdb=gdb if at_gdb else None)
        shot = WORK / name / "crash.png"
        if shot.exists():
            cls.texts[name] = screen_text(shot.read_bytes())

    @classmethod
    def read_record(cls, gdb, name):
        cls.records[name] = gdb.read(cls.sdram_record, RECORD.size)

    def record(self, name):
        rec = parse(self.records[name])
        self.assertEqual((rec["magic"], rec["bytes"]), (RECORD_MAGIC, RECORD.size))
        return rec

    def restarted(self, name):
        self.assertIn("the firmware requested a system reset", self.emu.logs[name], "Select restarts the player")

    def test_undefined_instruction_in_an_extension(self):
        for name in [n for n in ("undef", "undef-55") if n in self.records]:
            with self.subTest(name=name):
                rec = self.record(name)
                self.assertEqual((rec["kind"], rec["core"], rec["found"], rec["file"]),
                                 (UNDEFINED, CPU, "pc", "crash-test.rbx"))
                self.assertEqual(self.texts[name], [
                    "RAINBOS STOPPED", "", "CRASH-TEST.RBX", "CRASHED THE PLAYER:", "UNDEFINED INSTRUCTION",
                    f"AT 0X{rec['r'][15]:08X}", "ON THE CPU.", "", "IT STAYS OFF UNTIL ITS",
                    "FILE CHANGES. THE REPORT", "IS RAINBOS\\CRASH.TXT.", "", "PRESS ANY BUTTON TO", "RESTART."])
                self.restarted(name)

    def test_data_abort_in_an_extension(self):
        rec = self.record("data")
        self.assertEqual((rec["kind"], rec["core"], rec["found"], rec["file"]), (DATA, CPU, "pc", "crash-test.rbx"))
        self.assertEqual(self.texts["data"][4:7], ["DATA ABORT", f"AT 0X{rec['r'][15]:08X}", "ON THE CPU."])
        self.restarted("data")

    def test_crash_as_the_extension_loads(self):
        rec = self.record("init")
        self.assertEqual((rec["kind"], rec["found"], rec["file"]), (UNDEFINED, "pc", "crash-test.rbx"))
        self.assertEqual(self.texts["init"][2], "CRASH-TEST.RBX")
        self.restarted("init")

    def test_crash_in_apples_code(self):
        rec = self.record("core")
        self.assertEqual((rec["kind"], rec["core"], rec["found"], rec["r"][15]), (UNDEFINED, CPU, "none", APPLE_SITE))
        self.assertEqual(self.texts["core"], [
            "RAINBOS STOPPED", "", "THE FIRMWARE CRASHED:", "UNDEFINED INSTRUCTION", f"AT 0X{APPLE_SITE:08X}",
            "ON THE CPU.", "", "IF IT HAPPENS AGAIN, HOLD", "MENU AND PLAY AS THE APPLE", "LOGO SHOWS, TO START WITH",
            "NO EXTENSIONS.", "", "PRESS ANY BUTTON TO", "RESTART."])
        self.restarted("core")

    def test_the_next_start_reports_and_skips_the_extension(self):
        rec = parse(self.records["undef"])
        report = cat(WORK / "undef-next.img", "RainbOS/crash.txt")
        self.assertIsNotNone(report, self.emu.logs["undef-next"])
        self.assertTrue(report.startswith("RainbOS Video crash report, format 1\nfirmware: RainbOS dev, core sum 0x"))
        self.assertIn(", RetailOS 1.3\n", report)
        self.assertIn(f"fault: undefined instruction at {rec['r'][15]:#010x} on the CPU", report)
        self.assertIn("extension: crash-test.rbx, ", report)
        self.assertIn("found by the faulting address", report)
        self.assertIn("record: SDRAM past the core's .bss", report)
        self.assertIn(f"pc={rec['r'][15]:#010x}", report)
        skip = cat(WORK / "undef-next.img", "RainbOS/skip.txt")
        self.assertRegex(skip, rf"\n0x[0-9a-f]{{8}} {rec['file_bytes']} crash-test.rbx\n$")
        load = cat(WORK / "undef-next.img", "RainbOS/load.txt")
        self.assertIn(f"crash: the last start stopped on undefined instruction at {rec['r'][15]:#010x} in "
                      "crash-test.rbx, which stays out until its file changes\ncrash: the report is RainbOS\\crash.txt\n",
                      load)
        self.assertIn(SKIPPED, load)
        self.assertRegex(load, r"(?im)^load hello\.rbx ")
        self.assertNotIn("load crash-test.rbx", load)
        self.assertNotIn("requested a system reset", self.emu.logs["undef-next"])

    def test_a_crash_in_apples_code_marks_no_extension(self):
        report = cat(WORK / "core-next.img", "RainbOS/crash.txt")
        self.assertIn("extension: none: ", report)
        load = cat(WORK / "core-next.img", "RainbOS/load.txt")
        self.assertIn(f"crash: the last start stopped on undefined instruction at {APPLE_SITE:#010x} in RainbOS or "
                      "Apple's code; no extension is left out", load)
        self.assertIn("load crash-test.rbx", load)
        self.assertIsNone(cat(WORK / "core-next.img", "RainbOS/skip.txt"))

    def test_a_changed_file_loads_again(self):
        load = cat(WORK / "changed.img", "RainbOS/load.txt")
        self.assertIn("load crash-test.rbx version 1.1", load)
        self.assertNotIn("refuse", load)
        self.assertIsNone(cat(WORK / "changed.img", "RainbOS/crash.txt"))


if __name__ == "__main__":
    unittest.main()
