# insert

A per-track insert FX slot for the tape of the OP-1 Field, as an open-field pack (OS 1.7.3). Version 6 is stage 3 made easier to use: the slot, a low-pass, the page, a mark on the tape screen and a reset. (Stage 1 was a hook that does nothing, stage 2 one track at half its level.)

## Use

In tape mode a **short press of help** opens the page of the selected track's slot and closes it. Held, help shows the firmware's overlay as ever. T1 to T4 pick the track.

- **red**: the effect (off, low-pass, level), four detents a step
- **blue** and **ochre**: the effect's two values (low-pass: cutoff 60 Hz to 19.5 kHz, resonance)
- **grey**: the amount
- **shift and a knob's click**: that value back to where it starts (the cutoff open, resonance 0, level 100, amount 100); **shift and red's click**: the slot off

A new low-pass starts fully open and a new level at 100 %, so picking an effect changes nothing until a value is turned.

While any slot is on, the tape screen shows **FX and four boxes** right of the selected track's number: a box a track, lit where its slot is on (red for the selected track), dark where it is off. No mark: insert does nothing to the sound. FX in red with dark boxes: the slots are off because the unit was overloaded; turn a knob of the page.

The slots are kept with the tape. Tracks 1-4 only; tracks 5-8 need a change in `8 tracks`. See "Tracks 5-8" below. The effect works on the tape's playback, after the track's level and pan; what is played live through a track is not touched, and the tail of an effect ends when the tape stops. The tracks' own outputs stay dry.

## Adding an effect

Write a header like `fx_level.h` with a `run` (what it may do is said in `fx.h`) and add a line to `EFFECTS` in `insert.cpp`, at the end: a tape keeps an effect by its number. `gen_tables.py` writes the low-pass's table.

## How it works

One jump at the entry of the tape mixer, 0x8f01f4e0, which the tape driver calls once a 64-sample block. `8 tracks` patches the driver's call at 0x11a0829a and calls the same function, so both can run. The four tracks' own outputs come from the function at 0x8f01e3ec (track 0; a track is 0x200 bytes: left 64 words, right 64 words); the base it returns depends on a mode word, so call it and keep no address. The sums are the saturated sums of those outputs: `probe/` checks that in the emulator. It is not for a unit.

## Tracks 5-8

Why tracks 5-8 need a change in `8 tracks` (read in Faust's source of 2026-11-30, `build_b_play.cpp`; the unit runs 8 tracks v14, not checked against it): insert works on a track's own dry output, `sum += wet - dry` (or the exact rebuild near full scale), and stock gives that for tracks 1-4 (`0x8f01e3ec(t)`). 8 tracks resamples 5-8 in `op1f_mixer_ext` (its call at `0x11a0829a`) and adds them, after their gains, into a per-sample `sum_left`/`sum_right` and then into the stereo sums, before the stock mixer, where insert's hook sits; it keeps no per-track output ("Tracks 5-8 have no per-track output"). So at insert's hook tracks 5-8 exist only inside the sums, and redoing 8 tracks' resampling in insert would duplicate it and still need its result taken out. Asked of Faust (2026-12-04), smallest first: (1) the four extension tracks' `out_left`/`out_right` (after the strip's gains, before the tape level and the sum) kept in four exported 64-sample stereo buffers in stock's layout, with a block counter or written flag, so insert treats 5-8 as 1-4 from its own hook; or (2) a weak hook per extension track's block before the add (needs his per-sample loop turned per track). Insert's side: SELECTED_TRACK 4-7, slots and keeping for 8 tracks.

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

Version 3 ran on a unit on 2026-12-03 (base 54). The owner reports the tests of playback, each track, switching, level and pan, loud tapes, transport, recording, tracks 5 to 8 and the kept setting as passed. Cost on the unit: 7,490 cycles a block on average, 13,800 at most (1.3 % and 2.4 %). The unit froze once, under a heavy patch (audio load 81.5 %, peaks 88.3 %, with the tape stopped), as recording started with T4 on and the sound crackling: the screen, keys and USB stopped and the sound went on. Likely overload; what share the pack had is not known, and the same patch without it was not tried. A later start the same evening (found in a log read afterwards) shows the same load (81.5 %, tape stopped) with version 3 on T4: as the tape started, 35 blocks ran over the 1,451 us they have, most by no more than the 19 us version 3 cost, and the unit went on. So the pack can be what tips a unit that is already full.

Version 4: emulator only. A cheap way where nothing is near clipping (the long way otherwise), a valve for overload, a log line without a limit. The harness: 0 wrong in 409,188 blocks of three random sessions (before the valve's numbers changed) and 36,121 after. Against a tape recorded at half level as version 3 (-136 dB or better; loud -154 dB). Cost with the emulator's timing: about 5,200 cycles on average, 9,200 at most (version 3: 9,070 and 13,041). The valve: open with 60 % of a block burned on the audio thread, closed at 75 % and 90 %; open through a 7-minute play and a 90-second random session with the emulator's timing (the final build). The first draft of the valve would have closed on a clock 7 cycles off, after some 3 minutes; the final one was held to 8 simulated hours of it. The three 4-minute random sessions with the chip's hazard checks ran on that draft, whose sound path is the same.

Version 4 ran on a unit on 2026-12-03: 303,841 blocks of play (7 minutes 20), the valve never closed, about 3,600 cycles a block on average (0.6 %), mostly 9,200 to 9,800 at most (15,290 once), no audio errors. The long way never ran on the unit: its tape mix stayed 6 dB under full scale.

Version 5: emulator only, base 54's set. The harness: 0 wrong in 77,523 blocks, 202,553 clipped samples. The low-pass: the chip's answer is bit for bit the Mac's; -3 dB at the cutoff, 12 dB an octave, 18 dB of resonance at most; -109 dBFS or less left over in silence; worst roughness -65 dB for a jump of the cutoff across its range (-96 dB still). All slots off is bit for bit the same as no pack. Twenty short presses: 10 opened, 10 closed. Random sessions of 2 minutes: no new kinds of error, no hazard in the pack. Cost with the emulator's timing: one low-pass 9,100 cycles on average, 13,500 at most (1.6 and 2.3 % of a block); four low-passes 25,300 and 33,800 (4.4 and 5.8 %).

Version 5 was put on a unit on 2026-12-03 and started without errors; its page, sound and cost are not tried there yet.

Version 6: emulator only, base 54's set with 8 tracks. The tape screen is screen 27 in all four tape styles (`tape_type` 0 to 3), and the space right of the track's number is empty in every shot of all four, stopped and playing; the lanes scroll across the bottom, and 8 tracks fills it, so the mark is not there. Shots: the mark for tracks 1, 2 and 3 selected; a new low-pass at 19548 Hz, 0, 100; a new level at 100; shift and the clicks of blue, the third knob and red. The log line gives each slot's effect, values and amount.
