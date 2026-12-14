# 0244 list test

The extension behind [the list findings](../../docs/research/video-lists.md): "List Test" in Music after Audiobooks,
a six-row list whose row 1 opens a two-row list and whose other rows toggle a mark with `redraw_row`; an option on
every held row that opens the two-row list; an unmount function that logs; and `'Str '` `0x5f7e`, the main menu's
Music, replaced with "Musik".

```sh
python3 ../rainbos-tools/build_ext.py --model ipod-video-5g --firmware . --stock <Firmware-13.6.3> --out build research/0244-list-test
```
