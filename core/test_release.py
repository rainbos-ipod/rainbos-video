#!/usr/bin/env python3
"""Checks the 0.1.0 release of each Video model: rainbos-tools' release.py builds it, its manifest names the model,
the two models' patches are one core, and neither the repository nor the release holds Apple's bytes.

    python3 core/test_release.py

Needs Apple's files, as core/test_e2e.py does; a model whose file is missing is skipped. Writes under build/release-test.
"""

import hashlib
import json
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import MODEL_5G, MODEL_55G, REPO, SDK, STOCK, TOOLS  # noqa: E402
from build_ext import api_version  # noqa: E402
from models import model  # noqa: E402
from test_e2e import run  # noqa: E402

WORK = REPO / "build/release-test"
TAG = "v0.1.0"
# Every WINDOW bytes of Apple's file at a multiple of STRIDE go in an index, so any run of WINDOW + STRIDE bytes
# that a file shares with Apple's is found. Windows of one or two byte values, such as padding, are left out.
WINDOW = 32
STRIDE = 16
_index = {}


def index(stock):
    key = hashlib.sha256(stock).digest()
    if key not in _index:
        _index[key] = {stock[at:at + WINDOW] for at in range(0, len(stock) - WINDOW + 1, STRIDE)
                       if len(set(stock[at:at + WINDOW])) > 2}
    return _index[key]


def apple_runs(data, stock):
    """Offsets in data where a run of at least WINDOW + STRIDE bytes of stock appears."""
    windows = index(stock)
    return [at for at in range(len(data) - WINDOW + 1) if data[at:at + WINDOW] in windows]


class Release(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = [m for m in (MODEL_5G, MODEL_55G) if STOCK[m].exists()]
        if not cls.models:
            raise unittest.SkipTest("neither Firmware-13.6.3 nor Firmware-25.6.3 is here; see core/test_e2e.py")
        cls.out = {}
        for m in cls.models:
            out, assets = WORK / m / "release", WORK / m / "assets"
            run(sys.executable, TOOLS / "release.py", "--model", m, "--firmware", REPO, "--tag", TAG, "--stock",
                STOCK[m], "--core-only", "--out", out, "--assets", assets)
            run(sys.executable, TOOLS / "release.py", "--model", m, "--check-assets", assets)
            cls.out[m] = assets

    def manifest(self, m):
        return json.loads((self.out[m] / model(m).manifest).read_text())

    def test_the_manifest_names_the_model_and_its_stock_file(self):
        for m in self.models:
            with self.subTest(model=m):
                manifest, entry = self.manifest(m), model(m)
                self.assertEqual((manifest["version"], manifest["about"], manifest["api"]),
                                 ("0.1.0", "RainbOS 0.1", "{}.{}".format(*api_version(SDK))))
                self.assertEqual(manifest["compatibility"], {
                    "target": m, "retailos": "1.3", "apple_firmware": entry.stock,
                    "apple_firmware_sha256": entry.stock_sha256})
                patch = json.loads((self.out[m] / "rainbos-core.json").read_text())
                self.assertEqual(patch["stock_sha256"], entry.stock_sha256)

    def test_both_models_get_the_same_core(self):
        patches = [json.loads((self.out[m] / "rainbos-core.json").read_text()) for m in self.models]
        for p in patches:
            p.pop("stock_sha256")
        self.assertTrue(all(p == patches[0] for p in patches))

    def test_the_release_holds_no_apple_bytes(self):
        for m in self.models:
            with self.subTest(model=m):
                entry = model(m)
                stock = STOCK[m].read_bytes()
                osos = stock[entry.image_at:entry.image_at + entry.image_len]
                for f in sorted(self.out[m].iterdir()):
                    self.assertEqual(apple_runs(f.read_bytes(), stock), [], f.name)
                patch = json.loads((self.out[m] / "rainbos-core.json").read_text())
                for w in patch["writes"]:
                    data, at = bytes.fromhex(w["data"]), int(w["offset"], 16)
                    self.assertEqual(apple_runs(data, osos), [], w["offset"])
                    self.assertNotEqual(data, osos[at:at + len(data)], f"the write at {w['offset']} is Apple's own bytes")

    def test_the_repository_holds_no_apple_bytes(self):
        files = subprocess.run(["git", "ls-files", "-z"], cwd=REPO, capture_output=True, text=True).stdout.split("\0")
        stocks = [STOCK[m].read_bytes() for m in self.models]
        for name in filter(None, files):
            data = (REPO / name).read_bytes()
            with self.subTest(file=name):
                for stock in stocks:
                    self.assertEqual(apple_runs(data, stock), [])


if __name__ == "__main__":
    unittest.main()
