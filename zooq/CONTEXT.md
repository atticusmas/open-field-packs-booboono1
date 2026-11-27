# open-field EQ: where the work stands

Written 2026-11-26; steps 4 and 5 ran on the unit; step 6 (version 8, the T3 page) is built and not yet on the unit. Read this first in a new session, then
`~/open-field/eq-handoff.md` and the spec.

## Sources of truth

- **Spec:** Claude Docs doc "open-field EQ effect: design spec", https://claude.ai/artifact/SAMC1zn5wCo52qGkeSaRkz
  (read it with the Claude Docs connector: project id `cbc29a59-9330-48c1-a7dc-a1c005c7ef6f`, one tab). Not yet
  updated with the decisions below.
- **Handoff:** `~/open-field/eq-handoff.md` (untracked in the open-field checkout).
- **Design boards:** https://claude.ai/artifact/JQVR9cok6u7uBZsW5eHjRv (not read yet; needed for step 6).
- **open-field docs:** `docs/level-8.md` (effects), `level-4.md` (painting), `level-6.md` (audio-thread rules),
  `level-7.md` (kept values), `level-10.md` (heard values), `base.md`, `build.md`, `checking.md`. The header
  `module/build_r6e_card.h` wins where a doc disagrees.

## Rules agreed with the owner

- Don't touch the unit's firmware. Ask before anything that writes to the unit: the owner copies every pack himself
  (install page's packs section, + button, T1 to confirm, restart) and sends log zips from `~/Downloads`.
- Use `python3.12` for the tools.
- Unit logs: unzip into the session scratchpad, never into a repository. Quote only the lines that matter.
- The pack lives here, outside the open-field repo (its README keeps no packs there). This folder is not a git
  repository yet.

## Decisions made

| Question | Answer |
| --- | --- |
| Stock effect the EQ stands on | `nitro` (knob rows 64..16448, -32768..32767, 0..20643, 64..16448) |
| Gain | ±12 dB in 0.5 dB steps (49 values) |
| Frequency | Steps of a 24th of an octave above 20 Hz: f = 20 × 2^(s/24). "Feels okay" on the unit |
| Band ranges (steps) | blue 14..111 (30–494 Hz), ochre and grey 48..222 (80 Hz–12.2 kHz), red 159..231 (2–15.8 kHz) |
| Q presets | As the spec: bell/notch/band-pass 0.5, 1, 2, 4; shelves 0.5, 0.7, 1.0, 1.4 |
| Cut resonance (my choice, tune by ear) | Last section's Butterworth Q × 1, 1.5, 2.5, 4, capped at 8 (flat, mild, strong, extreme) |
| Smoothing | Type changes crossfade over 16 blocks (23 ms), one band at a time (others wait their turn); corner glides 1/8 of the way per block; Q also at most 1/64 preset a block (93 ms a click); gain also at most 0.125 dB a block (0.28 s for 24 dB) |
| Step 4 gestures (asked 2026-11-26) | Started in step 4: shift+turn gain, click next Q, press+turn kind. Hold (on/off) and shift+click (reset) in step 5 |
| First Q preset | Index 1 (bell Q 1, shelf Q 0.7). First frequencies: blue 56 (101 Hz), ochre 111 (494 Hz), grey 159 (1.98 kHz), red 207 (7.9 kHz) |
| Headroom | Between two bands that run, held at 2 FS (2^27 internal); output at FS |
| Page look (step 6, asked 2026-11-27) | The owner looked at the Mac previews and kept everything as previewed: `NUMERAL_STROKE` 0.7, `LABEL_STROKE` 1.0, sizes as settled the same day (numerals 30 px, label capitals 9 px, unit capitals 7 px, resonance words in the medium face, cap 16 px), and the ten defaults of ours: zero gain "0.0"; greyed gain #5A5A55; lit type label #ECECE6 with a 1 px underline in the band's colour; every readout dims the other three numerals to #8A8A84; N/A in the band's colour and the medium face; a readout on a switched-off band in the band's colour; SWITCHED OFF in the unit capitals, #8A8A84, at y 212, ground line kept; shift+click clears a readout, a frequency turn ends it, an LFO does not; gain over Q over type in one frame; the capitals' shapes and spacing. A look at Mac pictures only: the unit's screen decides at plan 05 |

Only blue and red offer cuts, so the worst case is 3 + 1 + 1 + 3 = 8 filter sections, not the spec's 12.

## Files here

| File | What |
| --- | --- |
| `recipe.json` | The pack's recipe. Sources by absolute path. Version 8 (step 6): effect `eq` on nitro, 4 values (blue, ochre, grey, red: the frequencies), 80,000 cycles declared, 4,096 bytes of state a place; input `eq_input`; keeps ask `eq_bands` in synth, drum, master. Its about text tells the gain rule and the readouts |
| `eq.cpp` | The effect: `eq_process` builds 4 `EqSet` from the values and the place's setting words, calls `eq_block`. Input function notes gestures (and counts frequency turns); frame function reads/writes `eq_bands`, applies gestures to the place whose page is up (D-13: shift+turn keeps the gain only on a bell and the two shelves), keeps each band's readout for 1.5 s, and paints through `PackSink` (`op1f_paint_mask`, `op1f_paint_box`): the base's text font is no longer used |
| `gen_glyphs.py` | Writes `eq_glyphs.h` from our own stroke drawings (lines and arcs, not traced from any font or picture): the BIG face (numerals, cap 30), LABEL (cap 9), UNIT (cap 7) and MID (cap 16, the resonance words and N/A). `NUMERAL_STROKE` (the numerals' and MID's weight) and `LABEL_STROKE` are the weight constants at its top |
| `eq_glyphs.h` | Made by `gen_glyphs.py`: the four faces as cover masks (`EQ_COVER`, 9,513 bytes). Don't edit by hand |
| `eq_page.h` | The page's pure code, shared by the pack and the Mac tests: palette, layout, frequency text, corners, readouts, the gain rule, the ground line, painting through a `Sink` template |
| `tests_page.cpp` | Mac tests of the page (test letters N, T, L, G, C, P, A, O, R) with a Mac sink that blends as the base does; `--preview DIR` writes the page states as PPM (convert to PNG with `sips`; pictures stay in the scratchpad, never in a repository) |
| `eq_filter.h` | All the filter code, shared by the pack and the tests (see "Filter design") |
| `eq_tables.h` | Made by `gen_tables.py`: g = tan(πf/44100) for 232 steps in 2^30ths, cut 1/Q in 2^29ths, reciprocal seeds. Don't edit by hand |
| `gen_tables.py` | Writes `eq_tables.h` |
| `tests.cpp` | Tests on the Mac against a double-precision reference (A–H, below) |
| `eq_card.s` | Made by the pack tool from the recipe. Don't edit by hand |
| `out/eq.pack` | The last built pack (version 8, step 6, 40,320 bytes, SHA-256 first 8 hex `4d957e87`, 80,000 cycles declared): built, **not yet on the unit**. Adds the T3 page of layout N. The size and SHA-256 are those of the build from the plan-04 worktree; they are to be taken again from the rebuilt pack in this checkout. Version 7 (step 5, 26,324 bytes, `b13b021e…`) was the last on the unit: hold (500 ms, no turn, no shift: band off/on; the click that ends it is not a Q) and shift+click (band's first settings, frequency via `op1f_param_set`) |

## Commands

From `~/open-field`. The pack tool refuses to overwrite: delete the old card or pack first.

```bash
python3.12 -I ~/open-field-eq/gen_tables.py
```

```bash
python3.12 -I ~/open-field-eq/gen_glyphs.py
```

```bash
rm -f ~/open-field-eq/eq_card.s && python3.12 -I tools/pack_build.py card --recipe ~/open-field-eq/recipe.json --out ~/open-field-eq/eq_card.s
```

```bash
rm -f ~/open-field-eq/out/eq.pack && python3.12 -I tools/pack_build.py build3 --recipe ~/open-field-eq/recipe.json --profile profiles/op1f-1.7.3.json --out ~/open-field-eq/out/eq.pack
```

```bash
clang++ -std=c++14 -O2 -Wall -o /tmp/eq_tests ~/open-field-eq/tests.cpp && /tmp/eq_tests
```

```bash
clang++ -std=c++14 -O2 -Wall -o /tmp/eq_page_tests ~/open-field-eq/tests_page.cpp && /tmp/eq_page_tests
```

```bash
clang++ -std=c++11 -Wall -Werror -fsyntax-only ~/open-field-eq/tests_page.cpp
```

The page's previews (`/tmp/eq_page_tests --preview DIR`, then `sips -s format png` on each `.ppm`) go to a folder in the session scratchpad, never into a repository.

Checks after each build:
- `open-xy/local/toolchain/bin/bfin-elf-objdump -t build/eq.cpp.o | grep UND` must list only `op1f_*` names (no runtime library).
- `... -d build/eq.cpp.o | grep -E ">:$|LINK 0x|\[--SP\]"`: stack, 1 KiB for process and everything it calls. Now `eq_band_block` LINK 204, about 300 bytes in all.
- `python3.12 -I tools/publish_check.py --forms-only ~/open-field-eq` must answer 0.
- Keep compiled listings in the scratchpad only.

## Filter design (eq_filter.h)

- Inside the EQ, samples are Q1.31 >> 5 (`EQ_HEAD`): full scale 2^26, 32× of room. Only `eq_out` saturates.
- Section: trapezoidal SVF (Zavalishin/Simper). Per sample: `v3 = x - s2; v1 = s1 - b·s1 + a2·v3; v2 = s2 + g·v1;
  s1 = 2v1 - s1; s2 = 2v2 - s2`; LP = v2, BP = v1, HP = x - k·v1 - v2. b = 1 - a1 = t/(1+t), t = g(g+k),
  a2 = g/(1+t). b is kept separately because at low corners a1 ≈ 1 and the resonance lives in 1 - a1.
- 6 dB/oct: one-pole TPT, G = g/(1+g).
- Coefficients `EqCoef {m, n, r}`: value m·2^-(31+n), m 31 bits normalized, n ≥ -2, r rounds the shift to
  nearest. A product is `__builtin_bfin_mult_fr1x32x32` then `__builtin_bfin_shl_fr1x32` (both inline, no library).
  On the Mac, `#ifndef __bfin__` emulations mirror the instruction sequence.
- Per-block coefficient math: `EqWide` normalized products (`eq_mulhi` from 16-bit pieces), `eq_recip` with 3
  Newton steps from a 32-entry table. No division anywhere.
- Silence rule: when a whole input block is exactly 0 and every state is below 2^12 internal (−84 dBFS), the
  states are cleared (otherwise rounding leaves about −91 dBFS of DC at 30 Hz).
- Kinds (`EQ_*`): 0 off, 1–4 HP 6/12/24/36, 5–8 LP 6/12/24/36, 9 low shelf, 10 high shelf, 11 bell, 12 notch, 13 band-pass.
  Non-cut kinds are one SVF with a mix y = m0·x + m1·v1 + m2·v2 (`eq_mix_run<MIX>`), coefficients signed `EqCoef`.
  Gain tables `EQ_GAIN_*` (A = 10^(dB/40) etc., 2^28ths) and Q tables `EQ_BELL_K`, `EQ_SHELF_K`, interpolated by glide.
- `Eq`: 4 `EqBand` in series, `fader` (the one band fading), one shared `was[64]`. `eq_block(e, l, r, n, EqSet[4], fresh)`.
  All bands off and none fading: bit for bit. Held at 2 FS between running bands.
- In `eq.cpp` a band's settings are one word per band per place (`words[17][4]`): kind index (bits 0–2), Q (3–4),
  gain 0..48 (5–10), off (11). Hosted places (32+) use the first settings for now.
- Kept member `eq_bands`: `{"bands":[[kind,gain,q,on],...x4],"version":1}`, kind = index in the band's list, gain in
  half dB −24..24. Read when `changed` tells of a place, or a place starts riding; written after a gesture.

Tests (all 25 checks pass, about 7 s): A coefficients ≤ 3×10⁻⁷ relative; B gain within 0.0006 dB above −60 dB; C no wraps with
full-scale square and noise at every setting, worst sample difference 5×10⁻⁶ FS; D exact silence 2 s after noise;
E no wraps with the frequency jumping every block; F HP/LP 36 extreme at 30 Hz with a full-scale 30 Hz sine:
clips at full scale, no wrap; G type changes: largest frame step 0.0165 (sine's own 0.0157; restarting gave
0.54); H corner and resonance jumps glide (flat 1.23× the sine's own step); I bell/notch/band-pass/shelves within
0.0012 dB of the double reference, 0 dB passes as it came; J 402 random four-band settings plus two worst by hand,
full-scale noise and square: no wraps, 6.5×10⁻⁶ FS against the held reference; K all four kinds changed at once:
one band fades at a time, done in 63 blocks, most 10 sections in a block; L gain and Q jumps at +12 dB: ≤ 1.02× the
sine's own step.

Compiled loop: 61 instructions per sample per section (was 95 before the native multiply and the g·v1 form).

## What ran on the unit (all on synth 2, nothing left out or switched off)

| Pack | Cycles a block, most / average | Page frame | What the owner said |
| --- | --- | --- | --- |
| crush (step 1, stock example) | 12,827 / 6,539 | ~0.44 ms avg, 7.4 ms max | worked |
| eq v1 (dry pass + page) | ~450 / 125 (one 5,952 spike) | ~0.47 ms avg, 11 ms max | knob presses do nothing (expected: no input fn yet) |
| eq v2 (one band, cuts) | 19,481 / 12,980 | ~0.36 ms avg | asked for smoothing of changes |
| eq v3 (smoothed) | 54,214 / 14,680–20,617 | ~0.31 ms avg, 8 ms max | "all smooth now" |
| eq v4 (four bands, defaults: 4 sections at 0 dB) | 67,264 / 53,291–56,670 | ~0.04 ms off the page, ~1.1 ms avg / 2 ms max with the page up | (sent the log only). Synth 2 and the master. Clicks stepped Q, shift+turn moved gain to −12 dB (master, bands 1 and 4). Press+turn not seen: the 32 gesture lines ran out on one shift+turn |
| eq v5 (idle 0 dB bands, cached coefficients, 4-instruction multiply) | 37,221 / 26,881–27,520 (3 sections running) | ~0.04 ms off the page | (log only). Own split: setting up ~1.5k avg, filtering ~22.8k avg / ~32k most for 3 sections avg, 4 most: ~7.6k a section a block (v4 ~14k); projected 10 sections ≈ 80k incl. the base's ~3k. **Press+turn works** (keys 61–64 down, then turns): band 1 and band 4 stepped through all six kinds. Clicks step Q. Settings read back after a restart (`synth 2: its bands read`, `master 0: its bands read`). The heavy case (36 dB/oct on blue and red) not measured: the 64 cost lines ran out first |
| (v4 in the log between) | 102,284 most, 3 over | | v4 went over its 84k at least 3 times |
| eq v6 (31 s, no gestures, last session's settings) | 60,917 / 42,253–42,810 | | Own split: setting up 1.7–2.8k avg, 11.4k most; filtering 39–40k avg, 53.8k most; sections 6 avg, 7 most: 6.7–7.7k a section. Projected 10 sections (fade HP24↔HP36 with red LP36) ≈ 80–85k: at or just over 84k. Fade test asked for again |
| eq v6, fades (2 more sessions) | 69,883 / 42,438–49,495, 0 over | | Blue stepped hp6..notch and back on the master with red lp36: 9 sections most, filtering 64,092 most (~7.1k a section). Steady 7 sections 55–61k. Extrapolated 10 sections ≈ 77k. Recipe now declares 80,000 (takes effect in the next build). Settings read back at every start; clicks step the cut's resonance. Not yet: a preset saved and loaded, and what the owner heard |
| eq v7 (step 5, synth 2, 103 s) | 62,818 / 25,904–26,423 before the page, 0 over | ~1 ms avg, 0.7 ms least, 8.3 ms most with the page up (v6 the same) | (log only). **Hold works**: band 1 `held: off` (sections 3 → 2 avg), then `held: on again`. **Shift+click works**: bands 1–4 `shift+click: its first settings`, after which 0 sections run (all four first kinds idle at 0 dB). 'eq' took 10 downs and 10 ups. v6 in the session before: one 108,176 peak (3 over) while the door's confirm page was being put together on a copy: the whole unit was busy, not the EQ alone |

The 54,214 is probably a fade, where both filters run. Unknown: which settings each cost line belongs to.

## Step 4 (built 2026-11-26, not yet on the unit): what was planned

1. Four bands in series inside the internal scale (eq_in once, eq_out once). Values: four frequencies (recipe params
   = the four bands with the ranges above). Remove the temporary type/res knobs.
2. General section output mix for bell, notch, band-pass, shelves: y = m0·x + m1·v1 + m2·v2 (Cytomic):
   bell k = 1/(Q·A), m1 = k(A²−1); low shelf g/√A, m1 = k(A−1), m2 = A²−1; high shelf g·√A, m0 = A², m1 = k(1−A)A,
   m2 = 1−A²; notch m1 = −k; band-pass m1 = k. A = 10^(dB/40), 49 gains: precompute A, √A, 1/A tables in gen_tables.
   Smooth gain (glide like pos). Gain is remembered when the type has none.
3. Types per band: blue = low shelf, HP 6/12/24/36, notch; ochre = bell, notch, band-pass, low shelf; grey = bell,
   notch, band-pass, high shelf; red = high shelf, LP 6/12/24/36, notch. Defaults: low shelf, bell, bell, high shelf.
4. Kept list (level 7) for type, gain, Q preset, on/off of each band (16 numbers): one key with files synth, drum,
   master. Read on `changed`/load in the frame function, pass to the audio thread as single words.
5. Budget: worst 8 sections plus fades. Measured v3 peak 54k for 3+3 sections during a fade, so the full EQ may pass
   84,000 during fades: consider fading only the changed band (it already is per band), dropping rounding adds, or
   sharing eq_in/out. Declare from measurement, ≤ 84,000.

After step 4 is tried on the unit: step 5 gestures (hold and shift+click; check press+turn keys 61–64 and hold vs click on the unit), step 6 the T3
page (layout N, animals; read the design boards), step 7 fx train hosting.

## Cost work after v4 (version 5)

v4 cost ~14k cycles a section a block, so the worst 10 sections would be ~130k. Version 5: a bell or shelf at exactly
0 dB is skipped (`idle`, states cleared, restarts from rest; test M); filters recomputed only when kind/pos/rpos/gpos
moved (`eq_filt_cached`); `eq_wide` normalizes with one `SIGNBITS`; `eq_frmul` is inline asm of 4 instructions
(drops the low×low partial product; the Mac emulation drops it too). It logs `eq: 1024 calls: setting up … filtering
… sections …` (64 lines), so the cost per section can be read directly. Gesture lines raised to 64.

## Step 5 (version 7, built 2026-11-27, hold and shift+click tried on the unit)

The owner answered "pass" to listening and the preset test: taken as go on. Holds are timed by the frame function from
the first frame that sees the press (`presses`, `press_ms`); `held_press` (frame-written) tells the input function to
ignore that press's click. Shift+click counts in `resets`: taken on `OP1F_DOWN_SHIFT`, on `shift`, or when the press
itself was shifted. On the unit (log of 2026-11-27 03:13): shift+click arrives as 54–57 and resets the band; a hold switches it off and on. The owner (2026-11-27): the 500 ms hold feels right; saving and loading a preset brings the settings back; it sounds correct. In fx train the EQ runs, but its page cannot be opened from the train: the owner sees the same for every pack's effect there, so it is a limit of fx train or the base today, not of this pack (step 7).
Log lines `eq: <place>, band B: held: off` / `held: on again` / `shift+click: …`.

## Step 6 (version 8, built 2026-11-27, not yet on the unit)

The T3 page of layout N, from the design board. Four corners: blue top left, ochre bottom left, grey top right, red bottom right. Each corner has the band's type in capitals (in the band's colour), the frequency as a big numeral and its unit in grey (HZ, KHZ). A dashed ground line sits at the bottom middle. Nothing is painted inside x 128..351, y 90..159 (Phase 7's area).

- **Made from our own drawings.** Numerals, labels and units are cover masks that `gen_glyphs.py` makes from our own stroke drawings (lines and arcs) and `op1f_paint_mask` paints. The base's text font is no longer used: the pack's only paint calls are `op1f_paint_mask` and `op1f_paint_box`.
- **Sizes** are board N's: numerals 30 px of ink, label capitals 9 px, unit capitals 7 px (D-03 as revised, the owner's answer of 2026-11-27). The resonance words (FLAT, MILD, STRONG, EXTREME) and N/A stand in the numeral's place in a medium face, cap 16 px, on the numeral's baseline (D-10 as revised).
- **Weight.** `NUMERAL_STROKE` is 0.7: lighter than the research prototype's 1.0, at the owner's request ("thinner lines for parameter numbers"), confirmed on the previews (2026-11-27). It also sets the medium face. `LABEL_STROKE` is 1.0 (a full hairline), so the small capitals stay legible.
- **Frequency text** (D-05 to D-07): whole hertz below 1,000 Hz; from there tenths of a kilohertz, with the dot and the tenth left out when it is 0 ("2", "7.9", "10.2"). It follows the heard value held to the band's range, as before. Blue's top is 494 Hz, which is what `hz_of` shows (the figure every page since v1 has shown); the older 495 in this file was a slip.
- **Readouts** (D-09 to D-12): a turn of the gain (shift+turn) shows the signed gain with DB, a click shows the Q (with the resonance word on a cut, N/A on 6 dB/oct), a press+turn lights the type label. Each shows in its band's corner for 1.5 s after the last change, timed by the frame function, and dims the other three numerals meanwhile.
- **D-13**, the reason for version 8: shift+turn changes the gain only on a bell and the two shelves. On the other kinds the remembered gain is kept and its readout shows greyed.
- **Off states** (D-14, D-15): a band switched off by a hold is drawn whole in dark grey with OFF as its unit; the effect switched off draws all four corners that way and SWITCHED OFF at the bottom. The ground line stays (D-16).
- **Defaults of ours** (not from the board; the owner kept them all on the previews, 2026-11-27): zero gain reads "0.0"; the greyed gain is #5A5A55; the lit label is #ECECE6 with a 1 px underline in the band's colour two rows under it; every readout, a type change too, dims the other three numerals to #8A8A84; N/A is in the band's colour and the medium face; a readout on a switched-off band shows in the band's colour and the corner goes dark again when it ends; SWITCHED OFF is in the unit capitals, #8A8A84, centred at y 212; shift+click clears the band's readout, a turn of the frequency ends its corner's readout at once, an LFO does not; two gestures on one band in one frame show gain over Q over type; the capitals' shapes and spacing.

**What ran, and where.** On the Mac only. `gen_glyphs.py` twice gives the same `eq_glyphs.h`. `tests_page.cpp` ends "0 failure(s)" at c++14, and passes the c++11 `-Werror -fsyntax-only` guard. `tests.cpp` (the filters, untouched) ends "0 failure(s)". The test letters are N (first settings), T (frequency text), L (corner edges and rows), G (glyphs), C (corners against their parts), P (palette: the eight colours, no stray pixel), A (every kind, every readout, the widest of everything at once: no overlap, nothing in the middle), O (off states) and R (readouts, gain rule, timer, Q texts). The card says version 8 (`0x44524143, 64, 10, 8`). The pack builds (`pack_build.py build3`) at 40,320 bytes, SHA-256 starting `4d957e87`; its undefined names are all `op1f_*`, with `op1f_paint_mask` and `op1f_paint_box` in and `op1f_paint_text` out. `publish_check.py --forms-only` answers 0. Previews of eleven page states (rest, board, off-band, effect-off, gain, gain-greyed, q-bell, q-cut, type, two-readouts, widest), each at 1x and 2x, are in the session scratchpad as PNG; none is in a repository.

**This is not proof.** A Mac test, a build and a Mac picture say nothing of whether the unit's page looks right or is fast enough. The previews use the base's blend on black; the unit's screen may look different. `take_gestures`, the readout timer, the page-change clearing and D-13 on a real notch run only on the unit.

**Still to try on the unit (plan 05):** that the page shows and reads right on the unit's screen; that a readout appears at once on a turn and ends 1.5 s later; that shift+turn on a notch leaves the gain alone; that the hold and shift+click of version 7 still work; the page's frame cost (v7: about 1 ms average, 8.3 ms most) and the audio cost (unchanged code; 80,000 declared).

## To try step 4 on the unit

Copy `out/eq.pack`, pick `eq` on a synth sound, T3 for the page. Check: four bands audible (turn a knob with a
bell boosted); shift+turn changes gain; click steps Q; press+turn steps kind (unknown whether the unit sends turns
while a knob is held: the log line `eq: synth N, band B: press+turn …` says); save the sound, load another and back:
settings return; on the master too. Log lines to read: `effect: 'eq' this period` (cycles, most and average),
`cards: 'eq' frame call`, `keeps: 'eq' keeps 1 value(s)`, `eq: …`. Then set `cycles` from the most seen.

## Loose ends

- On this Mac, `tools/build_all.py` builds `base.pack` 100 bytes off the kept file (CI on the same commit matches),
  so 3 tests in `tools/tests` fail locally for that alone. Examples build identically. Cause not found; likely the
  local toolchain fetch (open-xy at `319a3145`, the docs name `f10f6bd`).
- Spec doc not yet updated with the decisions above (offered, not asked).
