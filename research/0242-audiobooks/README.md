# 0242 audiobooks

The scripts that `core/test_audiobooks.py` runs to make its disks from testlib's long audiobook set. They come from
rainbos-4g's `research/0052-audiobooks` (ticket 0052). Nothing here is part of the core, and nothing here holds
Apple's bytes.

| File | What it does |
|---|---|
| `bookmark.py` | sets every audiobook's database bookmark (`mhit + 0x6c`), so a book resumes near its end, and marks it as a book whose position is remembered (`mhit + 0xb1`), which 1.3 needs before it resumes from the bookmark and 3.1.1 does not |
| `chapters.py` | adds a QuickTime chapter track (`tref`/`chap` and a `text` trak) to a `testlib m4b` book |
| `dbpatch.py` | points one database entry at another file of the same name length, for the chapter book |
