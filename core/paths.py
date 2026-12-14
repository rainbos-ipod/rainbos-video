"""Where the builds and tests find the shared tools, and where the tests find Apple's firmware, the emulator and the
testlib disks. Each path can be overridden by its variable; Apple's firmware is never in this repository. rainbos-tools
and rainbow-emu are separate repositories, looked for beside this one.

Importing this puts rainbos-tools on sys.path, so core/build.py and the tests can import its modules: build_ext,
models and toolchain. RAINBOS_TOOLS names a checkout somewhere else."""

import os
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SDK = REPO / "sdk"
# The shared tools, rainbos-tools, by default checked out beside this repository.
TOOLS = Path(os.environ.get("RAINBOS_TOOLS", REPO.parent / "rainbos-tools")).expanduser().resolve()
if not (TOOLS / "build_ext.py").is_file():
    sys.exit(f"{TOOLS} is not rainbos-tools: check out https://github.com/rainbos-ipod/rainbos-tools beside this "
             "repository, or name it with RAINBOS_TOOLS")
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))
# This repository's models, by their ids in rainbos-tools' models.py: the 5G and the 5.5G, which run one core.
MODEL_5G = "ipod-video-5g"
MODEL_55G = "ipod-video-5-5g"
MODELS = (MODEL_5G, MODEL_55G)


def build_ext(model):
    """The extension builder's command after the interpreter, building against this repository's sdk/ for one model:
    run(sys.executable, *build_ext(MODEL_5G), "--stock", STOCK_5G, "--out", OUT, FOLDER)."""
    return (TOOLS / "build_ext.py", "--model", model, "--firmware", REPO)


HOME = Path.home()
STOCK_DIR = HOME / "ipod-research/video/stock"
# Apple's firmware for each model, from its restore image: iPod_13.1.3.ipsw (or iPod_20.1.3.ipsw) and iPod_25.1.3.ipsw.
STOCK_5G = Path(os.environ.get("RAINBOW_VIDEO5G_STOCK", STOCK_DIR / "x13/Firmware-13.6.3"))
STOCK_55G = Path(os.environ.get("RAINBOW_VIDEO_STOCK", STOCK_DIR / "x25/Firmware-25.6.3"))
STOCK = {MODEL_5G: STOCK_5G, MODEL_55G: STOCK_55G}
# rainbow-emu's --model for each.
EMU_MODEL = {MODEL_5G: "video5g", MODEL_55G: "video"}
EMU = Path(os.environ.get("RAINBOW_EMU", REPO.parent / "rainbow-emu/target/release/rainbow-emu"))
TESTLIB = Path(os.environ.get("RAINBOW_TESTLIB", TOOLS / "testlib/target/release/testlib"))
HELLO = REPO / "extensions/hello"
