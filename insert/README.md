# insert

A per-track insert FX slot for the tape of the OP-1 Field, as an open-field pack (OS 1.7.3). Work in stages:

1. A hook that does nothing (version 1).
2. **One track at half its level (version 2, this one).** Off at first; picked in the settings: shift + COM, T1, PACKS, insert.
3. A slot with a low-pass filter, and a page for track and amount.

Tracks 1-4 only. Tracks 5-8 need a change in `8 tracks`.

## How it works

One jump at the entry of the tape mixer, 0x8f01f4e0, which the tape driver calls once a 64-sample block. `8 tracks` patches the driver's call at 0x11a0829a and calls the same function, so both can run. The four tracks' own outputs come from the function at 0x8f01e3ec (track 0; a track is 0x200 bytes: left 64 words, right 64 words); the base it returns depends on a mode word, so call it and keep no address. The sums are the saturated sums of those outputs: `probe/` checks that in the emulator. It is not for a unit.

## Build

From the top of this repository: `python3.12 -I build.py --open-field ~/open-field insert`. The probe is not built by it.

## Tried

Version 1 (stage 1) ran on a unit on 2026-12-03, with base 54 (open-field 0.36), 8 tracks and the owner's other packs. The hook ran 27,556 times, the same number as 8 tracks counted blocks at its own call, at 2,756 to 2,758 in a full 4 seconds of play (689 a second). It ran only while the tape moved. No crash. One late audio block was logged while the tape and a synth played; its cause is not known. The sound was not compared by a measurement on the unit, only in the emulator.

Version 2 (stage 2): emulator only. A track on matches a tape that holds that track at half level to about -100 dB, for each of tracks 1-4. Off is bit for bit the same as no pack with base 49's set. With base 54's set it differs by -103.7 dB; that set's sound moves by up to -72.6 dB with the moment play is pressed, with no pack of this repository. Cost, with the emulator's model of the unit's timing: 3,121 cycles a block at most, 2,220 on average.
