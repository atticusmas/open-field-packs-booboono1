# insert

A per-track insert FX slot for the tape of the OP-1 Field, as an open-field pack (OS 1.7.3). Work in stages:

1. A hook that does nothing (version 1).
2. **One track at half its level (version 4, this one).** Off at first; picked in the settings: shift + COM, T1, PACKS, insert.
3. A slot with a low-pass filter, and a page for track and amount.

Tracks 1-4 only. Tracks 5-8 need a change in `8 tracks`.

## How it works

One jump at the entry of the tape mixer, 0x8f01f4e0, which the tape driver calls once a 64-sample block. `8 tracks` patches the driver's call at 0x11a0829a and calls the same function, so both can run. The four tracks' own outputs come from the function at 0x8f01e3ec (track 0; a track is 0x200 bytes: left 64 words, right 64 words); the base it returns depends on a mode word, so call it and keep no address. The sums are the saturated sums of those outputs: `probe/` checks that in the emulator. It is not for a unit.

## Build

From the top of this repository: `python3.12 -I build.py --open-field ~/open-field insert`. The probe is not built by it.

## Tried

Version 1 (stage 1) ran on a unit on 2026-12-03, with base 54 (open-field 0.36), 8 tracks and the owner's other packs. The hook ran 27,556 times, the same number as 8 tracks counted blocks at its own call, at 2,756 to 2,758 in a full 4 seconds of play (689 a second). It ran only while the tape moved. No crash. One late audio block was logged while the tape and a synth played; its cause is not known. The sound was not compared by a measurement on the unit, only in the emulator.

Version 2 never ran on a unit and is not to be used: on a tape loud enough to clip it was only 27 to 30 dB from right. Its other figures held.

Version 3 (stage 2): emulator only, with base 54's set. It makes the tape's saturated sum again, and a change glides over 1,024 samples (23 ms).

- The harness (`probe/soak.*`) held every sample to a model over 766,152 blocks, 9.5 million of the samples clipped, in three random sessions of 4 minutes and three of 3 minutes with jittered interrupts and dirty memory: 0 wrong, the tracks' outputs never changed.
- Held to a tape recorded at half level: -136 dB or better for each track, and -154 dB on a loud tape (tracks 1 and 4), from 0.5 s into play on. Before that the glide of the first play and the master's own memory show: -52 dB with the glide itself in the window. Off is bit for bit the same as no pack from 2.3 s on.
- Switching: the worst jump is -61.7 dB from the peak (-37.4 dB with the 1.5 ms glide of version 2, 0 dB with a hard switch).
- The emulator's checks of the chip's hazards name the same places with and without the pack, none in it; no new kind of error line in three seeds.
- Cost with the emulator's model of the unit's timing: 13,041 cycles a block at most in the last 4 s, 9,073 on average (about 1.6 % of a block); a track that plays only. A unit's figures are not known.

Version 3 ran on a unit on 2026-12-03 (base 54). The owner reports the tests of playback, each track, switching, level and pan, loud tapes, transport, recording, tracks 5 to 8 and the kept setting as passed. Cost on the unit: 7,490 cycles a block on average, 13,800 at most (1.3 % and 2.4 %). The unit froze once, under a heavy patch (audio load 81.5 %, peaks 88.3 %, with the tape stopped), as recording started with T4 on and the sound crackling: the screen, keys and USB stopped and the sound went on. Likely overload; what share the pack had is not known, and the same patch without it was not tried.

Version 4: emulator only. A cheap way where nothing is near clipping (the long way otherwise), a valve for overload, a log line without a limit. The harness: 0 wrong in 409,188 blocks of three random sessions (before the valve's numbers changed) and 36,121 after. Against a tape recorded at half level as version 3 (-136 dB or better; loud -154 dB). Cost with the emulator's timing: about 5,200 cycles on average, 9,200 at most (version 3: 9,070 and 13,041). The valve: open with 60 % of a block burned on the audio thread, closed at 75 % and 90 %; open through a 7-minute play and a 90-second random session with the emulator's timing (the final build). The first draft of the valve would have closed on a clock 7 cycles off, after some 3 minutes; the final one was held to 8 simulated hours of it. The three 4-minute random sessions with the chip's hazard checks ran on that draft, whose sound path is the same.
