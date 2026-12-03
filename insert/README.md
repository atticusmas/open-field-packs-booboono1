# insert

A per-track insert FX slot for the tape of the OP-1 Field, as an open-field pack (OS 1.7.3). Work in stages:

1. **A hook that does nothing (this version).** It counts tape blocks and says so in the log. The sound is untouched.
2. Halve one track's level.
3. A slot with a low-pass filter, and a page for track and amount.

Tracks 1-4 only. Tracks 5-8 need a change in `8 tracks`.

## How it works

One jump at the entry of the tape mixer, 0x8f01f4e0, which the tape driver calls once a 64-sample block. `8 tracks` patches the driver's call at 0x11a0829a and calls the same function, so both can run. The four tracks' own outputs come from the function at 0x8f01e3ec (track 0; a track is 0x200 bytes: left 64 words, right 64 words); the base it returns depends on a mode word, so call it and keep no address. The sums are the saturated sums of those outputs: `probe/` checks that in the emulator. It is not for a unit.

## Build

From the top of this repository: `python3.12 -I build.py --open-field ~/open-field insert`. The probe is not built by it.

## Tried

Version 1 (stage 1) ran on a unit on 2026-12-03, with base 54 (open-field 0.36), 8 tracks and the owner's other packs. The hook ran 27,556 times, the same number as 8 tracks counted blocks at its own call, at 2,756 to 2,758 in a full 4 seconds of play (689 a second). It ran only while the tape moved. No crash. One late audio block was logged while the tape and a synth played; its cause is not known. The sound was not compared by a measurement on the unit, only in the emulator.
