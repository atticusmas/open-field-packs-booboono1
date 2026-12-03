# Handoff: open-field 4-band parametric EQ (for Claude Code)

Owner: the owner, Toronto. OP-1 Field on OS 1.7.3 with open-field firmware working. Build on his Mac or Windows computer, because the Blackfin toolchain has no prebuilt Linux download.

## Read first
- Spec doc: https://claude.ai/artifact/SAMC1zn5wCo52qGkeSaRkz ("open-field EQ effect: design spec"). It is the source of truth for controls, band types, Q presets, what is saved, and the T3 page.
- Repo: lap0573/open-field. Read `docs/level-8.md` (effects), `docs/level-4.md` (painting), `docs/level-6.md` (audio-thread rules), `docs/level-7.md` (kept values), `docs/level-10.md` (heard values), `docs/base.md`, `docs/build.md`, `docs/checking.md`. Where a doc and a header disagree, the header is right.
- Design boards (layout N and the sound-reactive version "EqO"): https://claude.ai/artifact/JQVR9cok6u7uBZsW5eHjRv

## What to build
A level 8 effect, hosted by `fx train`, with 4 bands in one instance.
- The four values are the four band frequencies (the only LFO-able setting). Type, gain, Q preset and on/off (16 numbers) live in a level 7 kept list.
- Types: blue = low shelf, high-pass 6/12/24/36 dB/oct, notch. Ochre = bell, notch, band-pass, low shelf. Grey = bell, notch, band-pass, high shelf. Red = high shelf, low-pass 6/12/24/36 dB/oct, notch. No bells on blue or red.
- Gestures per knob: turn = frequency, shift+turn = gain, click = next of 4 Q presets, shift+click = reset, hold = disable, press+turn = step type.
- T3 page: layout N, corners, OP-1 line-art style, sound-reactive animals (whale/blue, tiger/ochre, rabbit/grey, bird/red). Colours blue #7AA4CC, ochre #C9A271, grey #B9BCAF, red #FF5B3B.

## Hard constraints (audio thread)
No floating point, no 64-bit multiply, no division except by powers of two, 1 KiB stack, sums held at full scale, no logging or waiting. `process` runs every 64-frame block at 44,100 Hz on Q1.31 stereo. Declared cost 1 to 84,000 cycles; the base switches the effect off at that place on overruns. Count on the audio thread, say it from the frame function.

## Suggested order
1. Install the toolchain and build and run one stock example (`crush`) on the unit, to prove the build path.
2. Dry-pass effect with the four values and a page that shows the numbers.
3. One band, fixed-point state-variable filter. Test low-frequency cuts and the extreme Q preset at 36 dB/oct first.
4. Four bands, then types, gains and Q presets, then the kept list.
5. Gestures. Check press+turn (keys 61 to 64) and hold versus click on the unit.
6. T3 page, then the sound-reactive animals. Measure frame time in the log.
7. Check `fx train` hosting and how to edit values on a wagon.

## Open decisions (ask the owner)
Gain range and step, frequency step and range per band, final Q values, which stock effect the pack stands on.

## Unverified (all cost figures are estimates)
Press+turn detection, hold vs click, editing hosted values on an `fx train` wagon, per-band metering cost, page paint cost, output clipping at large boosts.
