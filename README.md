# RainbOS Video

RainbOS is firmware for the iPod 5th generation (Video), the 5G and the late-2006 5.5G. It keeps Apple's own software
for that iPod, RetailOS 1.3, so the menus, syncing and playback you know stay the same, and lets you add features,
each one a file you can add or remove without rewriting the iPod's software again.

This is version 0.1, the first: the RainbOS core boots on Apple's 1.3 in the emulator, loads extensions, shows a
crash screen and fixes the bugs below. No one has run it on a player yet, and the installer does not offer the Video yet, so there is nothing
to install. RainbOS for the 4G mono is [rainbos-4g](https://github.com/rainbos-ipod/rainbos-4g).

## In every install

- **Safe start.** To run RainbOS with no features, hold Menu and Play from the reset until the menu shows. RainbOS
  checks them as the iPod starts reading its music. About then reads RainbOS safe.
- **A crash screen.** If a feature crashes, the iPod names it and leaves it out at the next start, instead of
  restarting over and over.
- **About** reads RainbOS and its version in place of 1.3.
- **Fixes for Apple's bugs** that 1.3 still has, the same as RainbOS for the 4G mono makes:
  - **Shuffle.** A rare timer reading no longer stops shuffling altogether, and the hidden mode that shuffles the
    songs inside each album keeps each album's songs together.
  - **EQ.** Presets that boost, such as R & B, no longer clip loud music, and the EQ does the same work for fewer
    instructions.
  - **Long audiobooks.** Books long enough to need a version 1 `mdhd`, past about 27 hours at 44.1 kHz, open, though
    one resumed past that point still starts at the wrong place, a limit of 1.3's that RainbOS does not fix yet; and
    a book resumed in its last moments plays on instead of stopping or not starting.
  - **Large libraries.** Shuffle Songs takes 20 bytes a track less of the iPod's memory.

# For developers

This repository holds the Video's core, its extension SDK, a minimal example extension, the core's tests, and the
research notes behind them. It works as [rainbos-4g](https://github.com/rainbos-ipod/rainbos-4g) does for the 4G
mono: the tools every model's firmware and the extensions share live in
[rainbos-tools](https://github.com/rainbos-ipod/rainbos-tools), checked out beside this repository, and the tests run
in [rainbow-emu](https://github.com/rainbos-ipod/rainbow-emu).

## Two models, one core

The 5G and the 5.5G run the same 1.3 code. Apple lays it out for 512-byte sectors on the 5G (`iPod_13.1.3.ipsw` and
`iPod_20.1.3.ipsw`, which hold the same `Firmware-13.6.3` and `Firmware-20.6.3`) and for 2048-byte sectors on the
5.5G (`iPod_25.1.3.ipsw`, `Firmware-25.6.3`), so the files and their hashes differ while every address in the code is
the same. The installer has a model entry for each, `ipod-video-5g` and `ipod-video-5-5g`, in rainbos-tools'
`models.py`. One core build serves both: its patch for each model differs only in the stock file's SHA-256 it names.
[The firmware layout](docs/research/video-firmware-layout.md) has the measurements.

## Building

The core and extensions are C and assembly built with Apple's clang for ARM7TDMI (`--target=arm-none-eabi`), with
GNU binutils for `arm-none-eabi`, on a Mac. Every build reads Apple's firmware, which is never in this repository.
The builds need [rainbos-tools](https://github.com/rainbos-ipod/rainbos-tools) beside this repository, or named by
`RAINBOS_TOOLS`:

```sh
cd ~/code
git clone https://github.com/rainbos-ipod/rainbos-video
git clone https://github.com/rainbos-ipod/rainbos-tools
cd rainbos-video
curl -O https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2965.20080313.R45jT/iPod_13.1.3.ipsw
curl -O https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2967.20080313.Cnvkg/iPod_25.1.3.ipsw
unzip iPod_13.1.3.ipsw Firmware-13.6.3
unzip iPod_25.1.3.ipsw Firmware-25.6.3
T=../rainbos-tools
python3 core/build.py --stock Firmware-13.6.3              # the core for the 5G, into build/core
python3 core/build.py --stock Firmware-25.6.3              # the same core for the 5.5G
python3 $T/build_ext.py --model ipod-video-5g --firmware . --stock Firmware-13.6.3 extensions/hello   # one extension
python3 $T/release.py --model ipod-video-5g --firmware . --tag v0.1.0 --stock Firmware-13.6.3 --core-only \
    --out build/release/ipod-video-5g --assets build/assets/ipod-video-5g
python3 $T/release.py --model ipod-video-5-5g --firmware . --tag v0.1.0 --stock Firmware-25.6.3 --core-only \
    --out build/release/ipod-video-5-5g --assets build/assets/ipod-video-5-5g
```

`core/build.py` picks the model from the stock file's hash, or from `--model` without one. rainbos-tools'
`release.py` writes a release folder for one model at a time, with its manifest, `rainbos-video-5g-manifest.json` or
`rainbos-video-5-5g-manifest.json`, which names the model as its compatibility target. A release is built
`--core-only`: the extensions come from the extensions catalog, and none of rainbos-extensions' extensions lists a
Video model yet. The two models' release folders both hold a `rainbos-core.json`; how one GitHub Release carries both
is for the installer's releases by model (tracker ticket 0183).

Until the installer knows the Video (ticket 0185), [`tools/firmware_image.py`](tools/firmware_image.py) stands in for
it in the tests: it applies a patch to a stock file and moves `rsrc` and `aupd` along past the grown `osos`, giving a
firmware image rainbow-emu boots.

## Contents

- [`core/`](core/): the RainbOS core on 1.3: About's Version row reading "RainbOS X.Y", a safe-boot check, a crash
  screen drawn through the BCM2722 that leaves out the extension that crashed, a heap report on the data volume, the
  extension loader, and the 4G core's fixes for the bugs 1.3 shares. Its README is the developer guide.
- [`sdk/`](sdk/): the extension interface: `rainbos.h`, API 1.8, and `apple.ld`, the symbol file of 1.3's functions
  and the named hook sites.
- [`extensions/hello`](extensions/hello/): shows "Hello" as the version on the About screen. The core's tests build
  it, and it is the smallest worked example.
- [`docs/research/`](docs/research/): the Video's firmware layout and the core's address map on 1.3, measured from
  Apple's images. Findings, not design.
- [`research/0241-crash-test`](research/0241-crash-test/): an extension that crashes on purpose, for the crash tests.
- [`research/0242-audiobooks`](research/0242-audiobooks/): the scripts that make the audiobook test's disks.
- [`tools/firmware_image.py`](tools/firmware_image.py): the test stand-in for the installer, above.

## Running the tests

The end-to-end tests boot the firmware in [rainbow-emu](https://github.com/rainbos-ipod/rainbow-emu), `--model
video5g` and `--model video`: clone it and build it with `cargo build --release`. They also need Apple's two files and
rainbos-tools' testlib, built with `cargo build --release` in `testlib/` there. [`core/paths.py`](core/paths.py) finds
each one, and a variable overrides each default:

| Variable | Default |
|---|---|
| `RAINBOS_TOOLS` | `rainbos-tools` in a checkout beside this repository |
| `RAINBOW_TESTLIB` | `testlib/target/release/testlib` in rainbos-tools |
| `RAINBOW_EMU` | `rainbow-emu/target/release/rainbow-emu` in a checkout beside this repository |
| `RAINBOW_VIDEO5G_STOCK` | `~/ipod-research/video/stock/x13/Firmware-13.6.3` |
| `RAINBOW_VIDEO_STOCK` | `~/ipod-research/video/stock/x25/Firmware-25.6.3` |

```sh
python3 core/test_e2e.py      # the core and the loader booted end to end, on both models
python3 core/test_crash.py    # the crash screen, the report and the skipped extension
python3 core/test_release.py  # the 0.1.0 release of each model, without Apple's bytes
python3 core/test_lists.py    # lists, Options and a replaced string from an extension, on both models
python3 core/test_shuffle.py           # shuffle Bugs 2 and 3, against stock 1.3, on the 5G
python3 core/test_audiobooks.py        # the long audiobook fixes and the limits 1.3 does not have
python3 core/test_eq.py                # the EQ pre-cut, and the fast EQ against Apple's EQ
python3 core/test_now_playing_list.py  # the Now Playing list's memory and screens
```

A model whose stock file is missing is skipped. The fixes' tests run on the 5G alone: the fixes are the same bytes on
the 5.5G, which `test_e2e.py` checks.

## Thanks

RainbOS is inspired by [RepriseOS](https://github.com/RepriseOS), which brings patched firmware and extensions to the
iPod Classic 6th generation. The Video's address map started from the addresses iPod5.5Firm and ipod-enhanced
publish, each checked against Apple's image; no code of theirs is here.

## Licence

GPL-3.0. See [LICENSE](LICENSE).
