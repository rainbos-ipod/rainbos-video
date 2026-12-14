# Research: the Video's builds and firmware layout

> **Findings only.** Measured read-only from Apple's three 1.3 restore images, with prior art read as evidence.
> Nothing in this file is a design decision. Installer decisions live in
> [architecture-installer.md](https://github.com/rainbos-ipod/rainbos-ipod-installer/blob/main/docs/architecture-installer.md).
Ticket: 0172 (map 0170). Written in rainbos-4g and moved here when this repository was created (ticket 0241).
Session 2026-12-13, read-only; no player attached. Claims carry **V** (checked against the image or the code) or
**R** (reported by prior art, unchecked).

## Answer

The three 1.3 binaries hold **one `osos` program**, byte for byte, but **two `osos` hashes**, because the 5.5G's
build is laid out for 2048-byte sectors and pads every image to a multiple of 2048 bytes. `iPod_13.1.3.ipsw` and
`iPod_20.1.3.ipsw` carry the same file, laid out for 512-byte sectors. `iPod_25.1.3.ipsw` carries the same `osos`
code plus 1,536 zero bytes, the same `rsrc` file system behind 1,536 zero bytes, a re-encrypted `aupd`, and other
leading blocks. So the installer needs **two model entries**, one per layout, and the RainbOS core can be **one
build** for both, because the code addresses are identical. **V**

The `osos` ceiling is an address, as on the 4G mono: the image runs at `0x10000000` and Apple's initialised
statics start at `0x10800004`, so `osos` may grow to `0x800000` bytes, **829,244 bytes past the end of Apple's
code**. There is **no free disk space** after `osos`: `rsrc` starts where `osos`'s data ends in both layouts, so any
growth means moving `rsrc` (5 MiB) or shifting everything after `osos`. **V**

What the installer assumes today breaks in five places on a Video: the 512-byte image base, the 512-byte device
sector, the two-image directory, moving `aupd` rather than `rsrc`, and the player's hibernation image. The list is in
[changes the installer needs](#changes-the-installer-needs).

## Sources

| What | Where | SHA-256 |
| --- | --- | --- |
| `iPod_13.1.3.ipsw` | `https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2965.20080313.R45jT/iPod_13.1.3.ipsw` | `66aad071f960061dcfbdfe69773a698a59b9635c18ba9cb4478f57fd69306cb7` |
| `iPod_20.1.3.ipsw` | `https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2966.20080313.2WqrT/iPod_20.1.3.ipsw` | `351b19ec7f3eb6e4089a9598334a1f83aef097d88802826e51737f0420978142` |
| `iPod_25.1.3.ipsw` | `https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2967.20080313.Cnvkg/iPod_25.1.3.ipsw` | `840b2480ad5b692c098cb772c3d2bf8f58bf37557788782b596ac01c27ecdc32` |

The links come from Apple's iTunes version catalog
(`https://itunes.apple.com/WebObjects/MZStore.woa/wa/com.apple.jingle.appserver.client.MZITunesClientCheck/version`,
key `iPodSoftwareVersions`, families 13, 20 and 25), which gives `appldnld.apple.com.edgesuite.net` hosts; the same
paths answer on `secure-appldnld.apple.com`, and all three downloads came from there on 2026-12-13. Guessing the
bundle id fails: `061-2967.../iPod_13.1.3.ipsw` returns 403. The images and the extracted binaries live in
`~/ipod-research/video/stock/` (`x13/`, `x20/`, `x25/`), outside every repository.

Each IPSW holds `manifest.plist` and one binary. All three manifests give `BuildID` 103841792 (`0x06308000`),
`VisibleBuildID` 19955712 (`0x01308000`, shown as 1.3) and `FamilyID` 6; `UpdaterFamilyID` is 13, 20 or 25.

| Binary | Bytes | SHA-256 |
| --- | --- | --- |
| `Firmware-13.6.3` | 13,895,680 (`0xd40800`) | `0bcb7219a9a7c05fa1e742ac070b9e2ad5c58745fdd9ed67e58182be07d0ca47` |
| `Firmware-20.6.3` | 13,895,680 (`0xd40800`) | `0bcb7219a9a7c05fa1e742ac070b9e2ad5c58745fdd9ed67e58182be07d0ca47` |
| `Firmware-25.6.3` | 13,905,920 (`0xd43000`) | `c32abc5ffcd68df22df5c90f13c1df272456baa703648e8ce48c9e856ae0eeb9` |

`Firmware-13.6.3` and `Firmware-20.6.3` are the same file. **V**

The research repo's hashes are of each binary with its first `0x800` bytes cut off: `182632b6…` is
`Firmware-13.6.3[0x800:]` and `7830d134…` is `Firmware-25.6.3[0x800:]`. Its "binary size" column is the same
thing, 2,048 bytes short of the file. Those hashes don't identify anything the installer reads. **V**

Which hardware each family serves is **R**: the research repo labels 13 the 5G 30 GB and 20 the 5G 60 GB, and 25
the 5.5G (30 GB and 80 GB). It doesn't matter for the binary, since 13 and 20 are identical.

## Do the three binaries share one osos

| Image | 13 and 20 | 25 | Relation |
| --- | --- | --- | --- |
| `osos` data | `0x735a00` bytes, `f7b7670bafd1d6ac45effa00b4d314550c030218a953468cfc6057d6d80e6ea7` | `0x736000` bytes, `784ae3d5540fd2f89e8c947b93629e97f62a06dc311d9745aab143e4db6bb251` | 25 = 13 followed by 1,536 zero bytes |
| `rsrc` data | `0x500000` bytes, `7693b7bbf0fb8095820de3adbfe8cd98fc835d2462a5115db93bae75871fe736` | `0x500800` bytes, `080d43f7cf87fb4b4a3f079ce7f35731a217031bf59f1fc80cb87fa49821af11` | 25 = 1,536 zero bytes, then 13, then 512 zero bytes |
| `aupd` data | `0x106400` bytes, `0ad8225410acbb0a5522b00bc8f18c24a32d4864c8a4d1b8511547b9ac8a75c9` | `0x106800` bytes, `86c24824839bc8a94dd53a14fca64894eac6d60059ada1db6c0235008dbb0a87` | different bytes throughout |
| leading blocks | 512 bytes each | 2,048 bytes each | different for every image |
| header, `0x0` to `0x4200` | | | identical |

So:

- **`osos` is one program.** The bytes Apple's code occupies, `0x0` to `0x7358c4`, are the same in all three; only
  the zero padding to the directory length differs. iPod5.5Firm's `784ae3d5…` is the 5.5G's padded `osos`, so its
  hash check matches a 5.5G and not a 5G, though every one of its patch sites is the same on both. RetailOS tells
  the boards apart at run time from the `HwVr` hardware revision in SysInfo (iPod5.5Firm's `search-5g` note: the
  function at `0x130b30` turns Search off on generation `0xb` below revision `0x11`). **V** for the bytes, **R** for
  the run-time switch.
- **`rsrc` is one file system.** The same FAT12 volume (label `IPODRESOURC`, `MTOOL399`, 512-byte FAT sectors,
  10,240 sectors) sits at the start of 13's `rsrc` data and `0x600` into 25's, and 25's directory entry says so in
  its `entry` field (`0x600`). **V**
- **`aupd` differs.** Same checksum field (`0x0b19db1c`), different length and different bytes: the first 4 KiB of
  13's data occurs nowhere in 25's extent. The checksum is not a byte sum of either (`aupd` is encrypted), so Apple's tool computed it
  over something else, likely the plaintext. Each build's `aupd` hash therefore identifies its layout. **V**
- **The leading blocks differ** and look encrypted: the first 8 bytes are zero and the rest has no structure in any of
  the six. 13's 512-byte block is not inside 25's 2,048-byte block. **V**

## Header, directory and images

Both layouts share the header, measured from each binary (**V**), and agreeing with iPod5.5Firm's
`firmware-format.md` and Rockbox's `ipodpatcher.c` `read_directory` (**V**, read against the source):

| Offset | Value | Meaning |
| --- | --- | --- |
| `0x000` | `{{~~  /-----\   ` … | Apple's STOP banner; ipodpatcher refuses an area without it |
| `0x100` | `]ih[` | magic |
| `0x104` | `0x4000` | directory offset − `0x200`; the directory is at `0x4200` in both layouts |
| `0x108` | `0x010c` | u16, unknown; the 4G mono's 3.1.1 has the same |
| `0x10a` | `3` | format version; ipodpatcher knows 2 and 3 and warns on others |

The directory is at `word(0x104) + 0x200` **whatever the sector size**: ipodpatcher adds a fixed `0x200`, reads the
device sector that holds it, and indexes into it. The 5.5G's directory is therefore 512 bytes into its 2,048-byte
device sector `0x4000`. **V**

Every directory entry is 40 bytes, little-endian words: `!ATA`, type (byte-reversed), `id`, `devOffset`, `len`,
`addr`, `entry`, `checksum`, `vers`, `loadAddr`. `devOffset` is where the image's leading block starts in the
partition, and the data follows **one device sector later**: ipodpatcher sets `fwoffset = start + sector_size` and
reads image data at `fwoffset + devOffset`; iPod5.5Firm finds that offset by trying 2048, 512, 1024, 4096 and 0 until
the `osos` byte sum matches. Measured here, the sums match only at `0x200` for 13 and 20 and only at `0x800` for 25.
**V**

Layout of `Firmware-13.6.3` and `Firmware-20.6.3` (sector 512), partition offsets:

| Image | `devOffset` | Data | `len` | `addr` | `entry` | `checksum` | `vers` | `loadAddr` |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `osos` | `0x4400` | `0x4600` to `0x73a000` | `0x735a00` | `0x10000000` | 0 | `0x2c7c48f3` | `0xb012` | `0x187c0008` |
| `rsrc` | `0x73a000` | `0x73a200` to `0xc3a200` | `0x500000` | `0x10000000` | 0 | `0x18319bab` | `0xb012` | `0x187c0008` |
| `aupd` | `0xc3a200` | `0xc3a400` to `0xd40800` | `0x106400` | `0x10000000` | 0 | `0x0b19db1c` | `0xb012` | `0x187c0008` |

Layout of `Firmware-25.6.3` (sector 2048):

| Image | `devOffset` | Data | `len` | `addr` | `entry` | `checksum` | `vers` | `loadAddr` |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `osos` | `0x4800` | `0x5000` to `0x73b000` | `0x736000` | `0x10000000` | 0 | `0x2c7c48f3` | `0xb012` | `0x187c0008` |
| `rsrc` | `0x73b000` | `0x73b800` to `0xc3c000` | `0x500800` | `0` | `0x600` | `0x18319bab` | `0xb012` | `0x187c0008` |
| `aupd` | `0xc3c000` | `0xc3c800` to `0xd43000` | `0x106800` | `0x10000000` | 0 | `0x0b19db1c` | `0xb012` | `0x187c0008` |

All **V**. Notes on the fields:

- **Checksums.** `osos` and `rsrc` carry a 32-bit wrapping byte sum of their data, identical across layouts since
  padding is zeros. `aupd`'s is not a byte sum. iPod5.5Firm and ipodpatcher say the boot loader checks only the sum
  (**R**). **V** for the sums.
- **`vers`.** `0xb012` in every entry of every build: `0xb0` is the Video's model code (ipodpatcher's `getmodel` case
  `0xb0`, "Video (aka 5th Generation)") and `0x12` is 1.3. It does not tell a 5G build from a 5.5G build. **V**
- **`addr` and `entry`.** `osos` loads at `0x10000000` with entry 0. The 5.5G's `rsrc` gives `addr` 0 and `entry`
  `0x600`, the FAT's offset inside the data; since the same `osos` mounts either `rsrc`, RetailOS must read that
  field. **V** for the values, the reading is an inference.
- **`loadAddr`** is `0x187c0008` in every stock entry (the 4G mono's is `0x048d0040`). On a player it changes: after
  a flash the 5.5G's boot code set `aupd`'s to `0x10000000` and cleared the `hibe` entry (iPod5.5Firm
  `re/hibernation-restore.md`), and ipodpatcher writes `0xffffffff` into `osos`'s when it adds Rockbox. **R**
- **The `osos` program end.** `osos+0xe8` holds `0x7358c4`, the logical end, and `0x7358c0` holds the marker
  `55 aa 55 aa`; everything after it to the directory length is zero. ipod-enhanced updates `+0xe8` and the literals
  at `+0x308` and `+0xdec` when it extends `osos`. **V** for the values, **R** for whether they must change.
- **`rsrc` contents** (8.3 names, **V**): `/Resources/Fonts/` with `CJK.TTF` (3,446,748 bytes), two Helvetica, four
  monospace and one Podium font, and `/Resources/VideoCore/` with the BCM2722's `Boot/RENDER~1.BIN` and `VMCS.BIN` and
  six `Library/*.VLL` codecs (AAC, H.264, MPEG-4, player, passthrough, slideshow).

## The growth limit for osos

The start code makes the same literal-only comparison the 4G mono's does (**V**, decoded from the image):

```text
0x27c  e59f0084  ldr r0, [pc, #0x84]   ; literal at 0x308 = 0x047358c0
0x280  e59f1084  ldr r1, [pc, #0x84]   ; literal at 0x30c = 0x10800004
0x284  e1b00380  lsl r0, r0, #7        ; strip the tag, keep 25 bits
0x288  e1b003a0  lsr r0, r0, #7
0x28c  e1b01381  lsl r1, r1, #7
0x290  e1b013a1  lsr r1, r1, #7
0x294  e1500001  cmp r0, r1            ; 0x7358c0 vs 0x800004
0x298  cb097d37  blgt …                ; never taken: both operands are literals
```

So nothing reads the directory length at boot, and the ceiling is the layout. The scatter-load table at `osos+0x84064`
reads `0x0067e2a8, 0x10800004, 0x0004b7a8, 0x000eb12c, 0x1084b7ac`: it copies `0x4b7a8` bytes of initialised data
from image offset `0x67e2a8` to `0x10800004` and zero-fills `0xeb12c` bytes from `0x1084b7ac`. Apple's statics
therefore start at `0x10800004`, and an `osos` that runs at its own offsets must end by `0x800000`. **V**

| Budget | Bytes |
| --- | --- |
| Address ceiling past Apple's code (`0x800000 − 0x7358c4`) | **829,244** (about 810 KiB) |
| Past the 13/20 directory length (`0x800000 − 0x735a00`) | 828,928 |
| Past the 25 directory length (`0x800000 − 0x736000`) | 827,392 |
| Zero tail inside the 13/20 length (`0x735a00 − 0x7358c4`) | 316 |
| Zero tail inside the 25 length (`0x736000 − 0x7358c4`) | 1,852 |
| Free disk space between `osos`'s data and `rsrc`'s leading block | **0** in both layouts |

The 4G mono's equivalents were 233,716 bytes of address space and 236 bytes of disk slack, so the Video has 3.5
times the room once `rsrc` moves, and none before.

Aligned literal words pointing into the slack `[0x107358c4, 0x10800000)` number 70, against 5,018 into the statics
at `[0x10800000, 0x10a10000)`. All but two sit between `osos+0x408ea0` and `+0x590f8c`, in the resource data, and
look like pixel or table data (`0x10750000`, `0x107e1073`…). The two in code (`+0x20450 = 0x107e2602`,
`+0x6a778 = 0x107bab34`) are worth a look in 0177. iPod5.5Firm found no CPU write to the slack under emulation and
runs `osos` up to `0x7f9800` bytes on a real 5.5G, keeping `0x7f8000` as its own limit (**R**).

The 2,048 bytes between the 5.5G's `osos` data end and `rsrc`'s data are `rsrc`'s leading block, not a gap.
iPod5.5Firm counts them as free and puts patches there up to `osos` length `0x736800`, and when it moves `rsrc` it
copies the data only, not the leading block; the player boots and loads its fonts both ways (**R**). With the 4G
mono's finding that the loader's move never rewrote `aupd`'s block, this suggests the leading blocks bind nothing at
boot, but nobody has tested that on a Video, and the installer copies them anyway.

### Making room on the disk

`rsrc` (5 MiB) follows `osos` directly, then `aupd`, then on a player the hibernation area. Three ways to grow
`osos`, from prior art:

1. **Shift every image after `osos` forward** by the growth, rounded to a sector. Rockbox's `ipodpatcher`
   (`diskmove`) does this, moving images 2 to n and fixing their `devOffset`s, which on a player includes `hibe` and
   its 64 MiB of data. It is the most widely used method on Videos (**R**). It needs room past the hibernation area
   and rewrites the player's `hibe` entry.
2. **Move `rsrc` alone** past the hibernation area. iPod5.5Firm does this, placing `rsrc` at the first all-zero
   area after the last image while skipping a `0x1000 + RAM + 0x800` reserve when no `hibe` entry exists; on the
   owner's 64 MB 5.5G that put `rsrc` at `devOffset 0x4d44000` (data at `0x4d44800`), tested on the player (**R**).
   `aupd` and `hibe` stay put. It needs a partition of at least about 86 MB.
3. **Move `rsrc` into the hibernation area's place** after clearing the `hibe` entry. Nobody has done this, and the
   dump header's first word (1, perhaps a resume flag) is unexplained (**R**). Not recommended.

The 4G mono moves `aupd` (1 MiB) instead; on the Video `rsrc` is the image in the way. Which way RainbOS takes is for
0185.

## Sector size

| Variant | Layout in Apple's image | Disk-mode block size |
| --- | --- | --- |
| 5G (families 13 and 20) | 512 (**V**) | 512 (**R**) |
| 5.5G (family 25) | 2048 (**V**) | 2048 (**R**) |

The image layouts are measured. The disk-mode block size follows from them, since the boot loader must find each
image one device sector after its `devOffset`, and Rockbox says so in its history: commit `ef3e129b65` (2006-12-04)
"iPod Video G5.5 is presented as having 2048-byte _physical_ sectors to the PC", `3f85262de2` (2006-12-10) "5G
(512-byte sectors) and 5G (2048-byte sectors) images", `ae66c2b9ee` (2006-12-03) runtime detection of a 2048-byte
FAT32 volume on the Video, and `d772977c65` (2006-12-15) "Windows appears to require sector-aligned reads … for ipods
with 2048-byte sectors". Rockbox's `ipodvideo.h` sets `MAX_VIRT_SECTOR_SIZE 2048` and `DEFAULT_VIRT_SECTOR_SIZE 2048`
for one build that serves both, and `MAX_PHYS_SECTOR_SIZE 1024` for the drive. ipodpatcher reads the block size from
the OS (`DKIOCGETBLOCKSIZE`, `BLKSSZGET`) and `--format` refuses anything but 512. iPod5.5Firm reads `DeviceBlockSize`
from `diskutil` and its hardware tests open the 5.5G with a 2048-byte block. **R** for the device behaviour, **V**
that the sources say it.

The drive itself has 512-byte sectors; the 2048 is what Apple's disk-mode firmware presents over USB. On a 5.5G
everything the computer sees is in 2048-byte units: the MBR's start and length, the firmware area's image base, the
FAT32 volume's bytes per sector, and every read and write, which macOS raw devices and Windows require to be
block-aligned. Whether a 5G ever presents 2048 (a 5.5G board in a 5G case, say) and whether a 5.5G restored by
iTunes on a Mac uses 2048-byte APM blocks needs a player.

What an injector that assumes 512 does on a 5.5G:

- reads 512 bytes for sector 0, which a raw 2048-byte device refuses or short-reads;
- multiplies the MBR's LBAs by 512, landing a quarter of the way to the firmware area;
- if it got there, reads image data `0x200` after `devOffset` instead of `0x800`, so every byte sum fails;
- writes 512-byte runs, which a 2048-byte device refuses, and holds back a 512-byte directory sector that is not a
  device sector.

It fails before writing in every case, since the reads come first, but it cannot work.

## RAM

Both RAM sizes run the same `osos`. RetailOS reads the SDRAM size from the boot loader's SysInfo block
(`ldr r3, [r0, #0xe0]` at `0x13e8`) and sizes its heap from it (iPod5.5Firm `re/ram-limit.md`, **R**). Rockbox
builds one image for both and probes RAM at start-up (**R**). Which capacities have 32 MB is disputed: 30 GB models
are usually given 32 MB and 60/80 GB models 64 MB, but iFixit reports one board part number with both (**R**).

iPod5.5Firm says it cannot tell them apart from the disk. Two ways exist:

- **The `hibe` entry's length**, when the player has one: the hibernation handler at `osos+0x468` compares the entry
  length with a value plus `0x800` (`add r1, r1, #0x800; cmp r0, r1`, **V**), and on the owner's 64 MB 5.5G the length
  is `0x4000800` (**R**). The value is the RAM size by iPod5.5Firm's reading (**R**). A player whose boot code cleared
  the entry gives nothing.
- **SCSI inquiry**: ipodpatcher reads Apple's XML device information through vendor inquiry pages (`0xc0` lists
  them) and takes `<key>RAM</key>` from it, "only available for some models" (**R**). The installer doesn't read it
  yet. `SysInfo` on the music volume gives the model number, which implies the RAM only through a disputed table.

For RainbOS, RAM changes the heap that extensions load into and the hibernation area's size (`0x2001800` or
`0x4001800` with its boot page), not the core's addresses. A model entry does not need to split on it.

## USB identity

Every Video enumerates in disk mode as vendor `0x05ac`, product `0x1209` (**R**): `usb.ids` lists `1209 iPod Video`
and no other Video id, Rockbox's `ipodvideo.h` uses `USB_PRODUCT_ID 0x1209`, and Rockbox Utility has one
`usbid=0x05ac1209` for "iPod Video (5th gen)". The installer's `ipod_model` already names `0x1209` "iPod 5th
generation". So USB cannot tell a 5G from a 5.5G; the block size, the `aupd` hash and SysInfo can. Measuring one 5G
and one 5.5G (including `bcdDevice`) needs a player.

## What the player owns inside the firmware partition

- **The hibernation image `hibe`.** A player's directory has a fourth entry, `ebih`, after `aupd`. On the owner's
  64 MB 5.5G (**R**, iPod5.5Firm backups): a 4 KiB "boot page" (`booting!`, `hotstuff`, `battislo`) at partition
  `0xd43000`, right after `aupd`'s data; the entry at `devOffset 0xd43800`, `len 0x4000800`; an `0x800`-byte dump
  header at `0xd44000`, then 64 MiB of RAM from `0xd44800` to `0x4d44800`. The only `ebih` in `osos` is the literal
  pair `!ATA`, `ebih` at `osos+0x534` (**V**). The boot code writes a dump only while the entry exists, and the NOR
  start code may clear the entry (36 zero bytes and `0xffffffff`) after a flash while the area keeps its data (**R**).
  Where `hibe` sits on a 512-byte 5G needs a player; by analogy it starts about `0xd41800`.
- **Directory fields the player rewrites**: `aupd`'s `loadAddr`, perhaps `id`, and the `hibe` entry (**R**). The
  installer's assemble step already keeps `id` and `loadAddr` as the player has them.
- **Stale data.** A restore does not erase the partition, so old dumps and old images lie past the last image;
  iPod5.5Firm measured partitions of 64 MiB, about 125 MiB and 192 MiB, and old data at `0x6d00000` and `0x7d00000`
  (**R**). "All zero" does not mean free there, and the partition size of a stock player of each capacity needs a
  player.

## Draft model entries

Two entries, one per `osos` hash. Each value is marked **measured-from-image** or **needs-a-player**; values
reported by prior art but not measured count as needing a player. Field names the installer does not have yet are
marked *new*; [changes the installer needs](#changes-the-installer-needs) explains them.

### The 5G (families 13 and 20)

```toml
# The iPod Video 5th generation on RetailOS 1.3, as Apple's families 13 and 20 restore it: 512-byte sectors.
# See rainbos-video's docs/research/video-firmware-layout.md.

name = "iPod 5th generation (Video)"
build = "RetailOS 1.3"
format = "portalplayer-ata"

# new. The device block size, which is also each image's leading-block length and the MBR's unit.
# measured-from-image (the layout); needs-a-player (the block size disk mode reports).
sector_size = 512

# measured-from-image. Every entry of every 1.3 build; it does not tell 5G from 5.5G.
directory_version = 0xb012

# measured-from-image. Firmware-13.6.3, the same bytes as Firmware-20.6.3.
stock_sha256 = "0bcb7219a9a7c05fa1e742ac070b9e2ad5c58745fdd9ed67e58182be07d0ca47"
# measured-from-image. osos data, 0x735a00 bytes.
stock_osos_sha256 = "f7b7670bafd1d6ac45effa00b4d314550c030218a953468cfc6057d6d80e6ea7"
# measured-from-image. aupd extent, its 512-byte leading block included.
stock_aupd_sha256 = "feb416e2723c8cbf1a3e04fa308759da405410ea2ff43f136f603f6f8c460d41"
# new, measured-from-image. rsrc extent, its leading block included, to check a moved rsrc.
stock_rsrc_sha256 = "00bc6c3a04033051166dc66b6aeaffb4bc7eb4c613d5cdf50172ca22ce94e0ae"

# needs-a-player. MBR entry 0 per ipodpatcher and iPod5.5Firm.
firmware_partition = 0

# new. The image that moves when osos grows past it, and where its leading block goes.
# moved_image: measured-from-image (rsrc follows osos with no gap).
# moved_offset: needs-a-player. Past a 64 MiB hibernation area if hibe starts near 0xd41800 as on the 5.5G;
# needs the player's partition size and hibe entry. Replaces moved_aupd_offset.
moved_image = "rsrc"
moved_offset = 0x4d44800

# measured-from-image. Statics begin at 0x10800004 and osos runs at its offsets.
max_osos_len = 0x800000

# needs-a-player. usb.ids and Rockbox give 0x1209 for every Video.
[usb]
vendor = 0x05ac
product = 0x1209

# measured-from-image: URL and file hash, downloaded 2026-12-13. Hardware labels are reported, not measured.
[[stock_downloads]]
label = "iPod 5th generation (Video), 30 GB"
url = "https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2965.20080313.R45jT/iPod_13.1.3.ipsw"
sha256 = "66aad071f960061dcfbdfe69773a698a59b9635c18ba9cb4478f57fd69306cb7"

[[stock_downloads]]
label = "iPod 5th generation (Video), 60 GB"
url = "https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2966.20080313.2WqrT/iPod_20.1.3.ipsw"
sha256 = "351b19ec7f3eb6e4089a9598334a1f83aef097d88802826e51737f0420978142"
```

### The 5.5G (family 25)

```toml
# The iPod Video 5th generation, late 2006 ("5.5G"), on RetailOS 1.3: 2048-byte sectors.
# See rainbos-video's docs/research/video-firmware-layout.md.

name = "iPod 5th generation (Video, late 2006)"
build = "RetailOS 1.3"
format = "portalplayer-ata"

# new. measured-from-image (the layout); needs-a-player (the block size disk mode reports; R: 2048).
sector_size = 2048

# measured-from-image.
directory_version = 0xb012

# measured-from-image. Firmware-25.6.3.
stock_sha256 = "c32abc5ffcd68df22df5c90f13c1df272456baa703648e8ce48c9e856ae0eeb9"
# measured-from-image. osos data, 0x736000 bytes: the 5G's osos and 1,536 zero bytes.
stock_osos_sha256 = "784ae3d5540fd2f89e8c947b93629e97f62a06dc311d9745aab143e4db6bb251"
# measured-from-image. aupd extent, its 2048-byte leading block included.
stock_aupd_sha256 = "8a611b3364e65b9a23c8a9a4abdd6dbc8f4971fa170870a24f3a208514293af8"
# new, measured-from-image.
stock_rsrc_sha256 = "2c415c75727114579db08ba164698b5cbfd71fd7eb8fd4524462750101bd4faa"

# needs-a-player. MBR entry 0, counted in 2048-byte blocks.
firmware_partition = 0

# new. moved_image measured-from-image; moved_offset needs-a-player: the end of the 64 MiB hibernation area on
# iPod5.5Firm's 5.5G (hibe data ends at 0x4d44800), so rsrc's leading block starts there. Needs a partition of at
# least 0x5245800 bytes (86,267,904).
moved_image = "rsrc"
moved_offset = 0x4d44800

# measured-from-image.
max_osos_len = 0x800000

# needs-a-player.
[usb]
vendor = 0x05ac
product = 0x1209

# measured-from-image: URL and file hash, downloaded 2026-12-13.
[[stock_downloads]]
label = "iPod 5th generation (Video, late 2006)"
url = "https://secure-appldnld.apple.com/iPod/SBML/osx/bundles/061-2967.20080313.Cnvkg/iPod_25.1.3.ipsw"
sha256 = "840b2480ad5b692c098cb772c3d2bf8f58bf37557788782b596ac01c27ecdc32"
```

Both entries share USB identity and directory version, so the installer picks between them by the block size the
disk reports and by the `aupd` hash it finds; 0182 owns that choice.

## Changes the installer needs

### firmware-format

1. **Image base by sector size.** `IMAGE_BASE` is a constant `0x200`; on a 5.5G each image's leading block and the
   gap to its data are `0x800`. `Entry::data` and `Entry::extent` need the sector size, from the model or detected
   the way iPod5.5Firm does (the base at which `osos`'s byte sum matches). The directory stays at
   `word(0x104) + 0x200` in both layouts; only the images move with the sector size.
2. **The directory's device sector.** `Directory::sector` returns `offset..offset + 512`, held back and written last.
   On a 5.5G it must be the 2048-byte sector that holds the directory, `0x4000..0x4800`.
3. **More than two images.** `images` and `osos_then_aupd` accept exactly `[osos, aupd]`. A Video file has
   `[osos, rsrc, aupd]` and a player `[osos, rsrc, aupd, hibe]`, or a cleared fourth slot (zeros and `0xffffffff`,
   which the `!ATA` scan already stops at). Parse every entry, find images by kind, and carry entries the installer
   doesn't touch (`hibe`, any other) through unchanged, byte for byte.
4. **Move `rsrc`, not `aupd`.** `assemble` moves `aupd` to `moved_aupd_offset` when `osos` reaches it. On the Video
   the image after `osos` is `rsrc`, so the layout needs a named image to move and its offset (`moved_image`,
   `moved_offset`), or the ipodpatcher-style shift of every later image. A moved `rsrc` keeps its whole entry,
   including `entry = 0x600` and `addr = 0` on the 5.5G, and its byte sum stays valid. The move must refuse a target
   that overlaps a `hibe` entry's extent or, without one, the reserve `0x1000 + RAM + 0x800` after `aupd`, and must
   not run past the partition.
5. **Zeroing vacated bytes.** `assemble` zeroes bytes the old directory gave to images. With `hibe` present it must
   leave `hibe`'s extent and the boot page before it alone.
6. **`aupd`'s checksum** is not a byte sum on the Video either; the current code already copies `aupd` verbatim.
   Keep it so, and keep the per-model `aupd` hash, since it is what tells the two layouts apart.
7. **Synthetic fixtures** for a 2048-byte, three-image layout, and for a player area with `hibe`.

### injector

1. **Sector size from the device.** `SECTOR = 512` drives the sector-0 read, `partition_device`'s offsets, the
   write runs in `differing_runs`, and every test. Read the logical block size from the OS: `DKIOCGETBLOCKSIZE` on
   macOS (or `DeviceBlockSize` from `diskutil info -plist`), `BLKSSZGET` or `/sys/block/<dev>/queue/logical_block_size`
   on Linux, `IOCTL_DISK_GET_DRIVE_GEOMETRY_EX` on Windows. `CHUNK` (1 MiB) is already a multiple of 2048.
2. **Sector 0** reads one device block, not 512 bytes. The MBR is in its first 512 bytes either way.
3. **MBR LBAs** are in device blocks: `partition_device` multiplies by the block size.
4. **Writes** are whole device blocks, and the held-back range is aligned to one.
5. **A guard** that refuses when the block size the device reports differs from the model's `sector_size`.

### installer-core and app

1. `recognise::firmware` and `checks` call `firmware_format::images`, so they inherit change 3 above; Rockbox
   detection (`osos.entry != 0` and "Loading Rockbox" in `osos`) holds on the Video, where ipodpatcher also shifts the
   later images, which the `aupd` hash survives.
2. `watch.rs` computes the firmware area from `SECTOR`; `backup.rs` stores sector 0 as exactly 512 hex bytes. Both
   need the device block size.
3. `Model` has one compiled-in entry (`ipod_4g_mono`); 0182 turns that into a list. With two Video entries on one
   USB identity, `supported` by USB alone is not enough: the pick needs the block size and the `aupd` hash.
4. `stock.rs` finds the binary as the `Firmware-` member of the IPSW, which works for `Firmware-13.6.3`,
   `Firmware-20.6.3` and `Firmware-25.6.3` as they are.
5. `sysfs.rs` already notes that sysfs counts 512-byte units whatever the sector size; no change.

## Open, needs a player

- The disk-mode block size of a 5G and of a 5.5G, and the USB descriptor of each, including `bcdDevice`.
- The MBR of a stock player of each capacity: firmware partition start and size, and the FAT32 volume's bytes per
  sector.
- The `hibe` entry and boot page on a 5G with 512-byte sectors, and the entry length on a 32 MB player.
- Whether the SCSI inquiry XML gives RAM, family and serial on each variant.
- Whether a Mac-formatted 5.5G uses 2048-byte APM blocks (0190).
