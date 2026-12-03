# insert

A per-track insert FX slot for the tape of the OP-1 Field, as an open-field pack (OS 1.7.3). Work in stages:

1. **A hook that does nothing (this version).** It counts tape blocks and says so in the log. The sound is untouched.
2. Halve one track's level.
3. A slot with a low-pass filter, and a page for track and amount.

Tracks 1-4 only. Tracks 5-8 need a change in `8 tracks`.

## How it works

One jump at the entry of the tape mixer, 0x8f01f4e0, which the tape driver calls once a 64-sample block. `8 tracks` patches the driver's call at 0x11a0829a and calls the same function, so both can run. The four tracks' own outputs come from the function at 0x8f01e3ec (track 0; a track is 0x200 bytes: left 64 words, right 64 words); the base it returns depends on a mode word, so call it and keep no address. The sums are the saturated sums of those outputs: `probe/` checks that in the emulator. It is not for a unit.

## Build

From an open-field checkout with its toolchain (`PROJECT` is this folder; the tools do not overwrite, and the recipe names its sources by absolute path):

    python3.12 -I tools/table_build.py --profile PROJECT/profile.json --table insert_table.s --out PROJECT/insert_table.s
    python3.12 -I tools/pack_build.py card --recipe PROJECT/recipe.json --out PROJECT/insert_card.s
    python3.12 -I tools/pack_build.py build3 --recipe PROJECT/recipe.json --profile PROJECT/profile.json --out PROJECT/out/insert.pack

## Tried

Emulator only. Nothing has run on a unit yet.
