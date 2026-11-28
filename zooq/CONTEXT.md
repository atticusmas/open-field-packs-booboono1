# open-field EQ: where the work stands

Written 2026-11-26; steps 4, 5, 6 and 7 ran on the unit (step 6, version 8, the T3 page: tried on the unit 2026-11-27; the owner asked for a finer, accelerating frequency sweep as a follow-up; step 7, version 9, the animals: tried on the unit 2026-11-27, the owner: "everything looks as expected", figures under "## Step 7"). Read this first in a new session, then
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
| Smoothing | Type changes crossfade over 16 blocks (23 ms), one band at a time (others wait their turn); corner glides 1/8 of the way per block; Q also at most 1/64 preset a block (93 ms a click); gain also at most 0.125 dB a block (0.28 s for 24 dB). During a type change's fade both kinds' filters follow the glide, as in version 9 (the hold of the old kind's filter was withdrawn, next row) |
| The hold of the old kind's filter (G-07-10, **withdrawn** 2026-11-28) | Offered at plan 07-08 (task 2) as one of two: approve the hold, or keep only the trade of the two filters at a fade start. The owner first answered `approve-hold`, with no words for the Smoothing row. The hold was built and tried on the Mac (nothing of it ran on the unit): `T. smooth` failed, the largest frame-to-frame step on the glide routine's sine with fades and every knob moving being 0.0701201 of full scale against version 9's 0.0413445 (1.70 times, bound 1.1 times), at blocks 58 and 66, where blue flips a second time inside its own fade while knobs move. A variant that worked the old kind out afresh in each fade's first block still gave 0.0640 against 0.0420, so the jump was the hold itself. Shown those figures, the owner answered `trade-only` (2026-11-28). So version 10 keeps only the trade: at a fade start the band's two filters swap places word for word (`eq_trade`), so the kind that played the block before is not worked out again (blue's flips: 3, 0, 0, 0, 0 sections, version 9: 5 each; at most 10 sections in a block, as in version 9), and the sound is version 9's bit for bit in every case, with knobs still or moving, with or without a fade (`tests.cpp` S. and T., the comparison in the session scratchpad reads 0, 0, 0). The tried hold's diff stays in the session scratchpad only |
| Step 4 gestures (asked 2026-11-26) | Started in step 4: shift+turn gain, click next Q, press+turn kind. Hold (on/off) and shift+click (reset) in step 5 |
| First Q preset | Index 1 (bell Q 1, shelf Q 0.7). First frequencies: blue 56 (101 Hz), ochre 111 (494 Hz), grey 159 (1.98 kHz), red 207 (7.9 kHz) |
| Headroom | Between two bands that run, held at 2 FS (2^27 internal); output at FS |
| Page look (step 6, asked 2026-11-27) | The owner looked at the Mac previews and kept everything as previewed: `NUMERAL_STROKE` 0.7, `LABEL_STROKE` 1.0, sizes as settled the same day (numerals 30 px, label capitals 9 px, unit capitals 7 px, resonance words in the medium face, cap 16 px), and the ten defaults of ours: zero gain "0.0"; greyed gain #5A5A55; lit type label #ECECE6 with a 1 px underline in the band's colour; every readout dims the other three numerals to #8A8A84; N/A in the band's colour and the medium face; a readout on a switched-off band in the band's colour; SWITCHED OFF in the unit capitals, #8A8A84, at y 212, ground line kept; shift+click clears a readout, a frequency turn ends it, an LFO does not; gain over Q over type in one frame; the capitals' shapes and spacing. A look at Mac pictures only: the unit's screen decides at plan 05 |
| Animals (step 7, asked 2026-11-27) | The owner looked at the Mac sheets (every animal's drawing and action, the roster, the page states, the lift-34 comparison) and answered "as-previewed": every drawing and every setting stays as previewed, nothing redrawn. The twelve values in force: (1) `ANIMAL_STROKE` 1.5 px; (2) `WHALE_LIFT` 0, the whale stands on the line; (3) no spout at rest, the small spout is its strength 1 build; (4) a cut counts like a boost, compensated by `EQ_COMP_Q8` (10^(12/20)) in `eq_level_for`; (5) the BIG animal stands still during a gain readout and resumes its loop after; (6) a press+turn that keeps the animal (HP 6 to 12, LP 6 to 12) pops it too; (7) `COVER_BITS` 4, 130,354 cover bytes of the 160,000 budget, pack 178,208 bytes; (8) hops and rears reach row 60, above Phase 6's reserved box; (9) ground animals' feet on row 159, the dashes on 160, fliers at y 108; (10) first values to tune from the unit's log: tick 120 ms, pop 3 x 70 ms, fall-off 0.75 a frame, thresholds -48, -30 and -12 dB of change; (11) the frame-time pass line for plan 07: the eq frame call at most 2.5 ms on average, at least 99 percent of frames at one interval, no paint refusal; (12) the version stays 9 until its unit run, and the first behaviour change after that run is version 10. Known and accepted, not fixed: the whale's BIG pose touches the lion's strength-3 roar arcs near x 200, y 146 (about 18 adjacent pixel pairs; the whale's pop frames and the lion's settle meet by 2), offered to the owner as an optional fix, which he did not ask for. A look at Mac pictures only: the unit decides at plan 07 |

Only blue and red offer cuts, so the worst case is 3 + 1 + 1 + 3 = 8 filter sections, not the spec's 12.

## Files here

| File | What |
| --- | --- |
| `recipe.json` | The pack's recipe. Sources by absolute path. Version 9 (step 7), built for the unit run that ends phase 7 (step 6 was version 8): effect `eq` on nitro, 4 values (blue, ochre, grey, red: the frequencies), 80,000 cycles declared (a measured cost moves it, nothing else; the ceiling is 84,000), 4,096 bytes of state a place; input `eq_input`; keeps ask `eq_bands` in synth, drum, master. Its about text tells the gain rule, the readouts and the animals. How the version moves: a version names a pack that goes to the unit (CLAUDE.md: a behaviour change gets a new version); every build of a step until its unit run carries that step's one new version (step 6: version 8, set once by plan 06-01, its later plans built under it, one unit run; step 7: version 9, set by plan 07-02, which every build up to the unit run in plan 07-07 carries); the builds of plan 07-01, before version 9 was set, were compile and link checks that never left the Mac; the first behaviour change after a unit run takes the next version (step 7's tuning after its unit run: version 10). This is the reading of the rule written down at plan 07-02; the owner kept it at plan 07-06 (as-previewed, 2026-11-27; a version a plan would have been one recipe line and one card each) |
| `eq.cpp` | The effect: `eq_process` builds 4 `EqSet` from the values and the place's setting words, calls `eq_block`. Input function notes gestures (and counts frequency turns); frame function reads/writes `eq_bands`, applies gestures to the place whose page is up (D-13: shift+turn keeps the gain only on a bell and the two shelves), keeps each band's readout for 1.5 s, and paints through `PackSink` (`op1f_paint_mask`, `op1f_paint_box`): the base's text font is no longer used. Step 7: `eq_process` hands each band's metered level over (`levels[place][band]`), `cost_count` has a fourth figure (the metering's cycles, `Eq.meter_cycles`), and `say_cost` writes it on its own line after the old one (`op1f_log` id 7, `eq: metering, 1024 calls: ...`, 256 at most; the id 5 line `eq: 1024 calls: setting up ...` keeps its text, its filtering figure now includes the metering) |
| `gen_glyphs.py` | Writes `eq_glyphs.h` from our own stroke drawings (lines and arcs, not traced from any font or picture): the BIG face (numerals, cap 30), LABEL (cap 9), UNIT (cap 7) and MID (cap 16, the resonance words and N/A). `NUMERAL_STROKE` (the numerals' and MID's weight) and `LABEL_STROKE` are the weight constants at its top |
| `eq_glyphs.h` | Made by `gen_glyphs.py`: the four faces as cover masks (`EQ_COVER`, 9,513 bytes). Don't edit by hand |
| `gen_animals.py` | Writes `eq_animals.h` from our own animal drawings (strokes, curves, circles, fills) with a two-layer rasteriser (ink and the band's colour, plus a shadow). `ANIMAL_STROKE` (the line weight), `WHALE_LIFT` (the whale's height above the line), `COVER_BITS` (8, or 4 if the projection passes the limit) and the cover projection for all 14 animals (limit 160,000 bytes, its last output line) are at its top |
| `eq_animals.h` | Made by `gen_animals.py`: the animals' cover masks and pose table (offsets, never pointers). Don't edit by hand |
| `eq_react.h` | The animals' pure frame-side code, shared by the pack and the Mac tests: the thresholds (`EQ_T1` to `EQ_T3`), the 120 ms four-phase loop on the frame clock, `eq_animals_fill` (what each spot shows). Later plans of step 7 add the fall-off, the roster, the pop and the gain growth |
| `eq_page.h` | The page's pure code, shared by the pack and the Mac tests: palette, layout, frequency text, corners, readouts, the gain rule, the ground line, painting through a `Sink` template |
| `tests_page.cpp` | Mac tests of the page (test letters N, T, L, G, C, P, A, O, R, and S, K, V, M, H, F for the animals) with a Mac sink that blends as the base does; `--preview DIR` writes the page states, the animal sheets and the roster as PPM (convert to PNG with `sips`; pictures stay in the scratchpad, never in a repository) |
| `eq_filter.h` | All the filter code, shared by the pack and the tests (see "Filter design"). Step 7: `eq_block` also meters each band's change to the sound (the largest difference between its output and its input, over every fourth frame, 16 blocks to a window) and `eq_meter_hand` hands it over as one word a band a place; it reads the sound and never writes it |
| `eq_tables.h` | Made by `gen_tables.py`: g = tan(πf/44100) for 232 steps in 2^30ths, cut 1/Q in 2^29ths, reciprocal seeds. Don't edit by hand |
| `gen_tables.py` | Writes `eq_tables.h` |
| `tests.cpp` | Tests on the Mac against a double-precision reference (A–M, below; N. to R. check the metering: every kind against the reference, the neighbours, what reads 0, the tones at fs/4 and fs/8, the sound bit-identical to version 8 by `EQ_V8_SUM`, `sizeof(Eq)`, the window). The letters of `tests.cpp` and of `tests_page.cpp` are each their own |
| `eq_card.s` | Made by the pack tool from the recipe. Don't edit by hand |
| `out/eq.pack` | The last built pack (version 8, step 6, 40,320 bytes, SHA-256 first 8 hex `4d957e87`, 80,000 cycles declared): built and **tried on the unit 2026-11-27** (synth 5, 204 s, the page up from 46 s). Adds the T3 page of layout N. The size and SHA-256 are those of the pack rebuilt in this checkout (the same bytes as the plan-04 worktree build). Version 7 (step 5, 26,324 bytes, `b13b021e…`) was the one on the unit before it: hold (500 ms, no turn, no shift: band off/on; the click that ends it is not a Q) and shift+click (band's first settings, frequency via `op1f_param_set`). Step 7: the file in `out/` is now version 9 as built at plan 07-06 (178,208 bytes, SHA-256 `b4232047881fe7ae6330735e0e2125cb51a03de70dda368b082a3a4145782fe1`, first 8 hex `b4232047`), version 9, tried on the unit 2026-11-27 (synth 2, 632 s in the log, the page up for 388 s of it; the door's log shows `eq.pack`, 178208 bytes, moved into place replacing 40320): it is now the last pack tried on the unit, version 8 the one before it |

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
| eq v8 (step 6, layout N, synth 5, 204 s) | 54,462 / 40,966 to 42,620, 0 over | avg 1.15 ms (9,090,181 us in all over 31 lines of 256 calls), least 548 us, most 10,105 us; frames at 1 interval: 99.6% (255 of 256); paint refusals: 0 | The owner: "all the tests passed by the way, controls, and lfo behaviour, on off states etc"; "the frequency sweeping needs to be more fine, for all bands and band types, if we can implement acelleration so the more you turn the faster it sweeps, and the less you turn the more fine that would be good, screen looked fast and responsiveness was good". Log: loaded at version 8, no `is left out`, no paint refusal. Audio cost is not like for like with v7 (3 to 7 sections ran here, 3 in v7; no audio code changed). Notes under "## Step 6" |
| eq v9 (step 7, animals, synth 2, 632 s in the log) | 66,058 / 3,228 to 42,403, 0 over; metering 0 to 2,399 on average, 8,467 most | avg 2.41 ms (51,298,287 us in all over 83 lines of 256 calls), least 984 us, most 32,950 us; frames at 1 interval: 99.8% (639 of 640); paint refusals: 0 | The owner: "everything looks as expected" (he did not go through steps 2 to 8 one by one). Log: no paint line at all, no `is left out`, 0 overs; but the log's second session starts mid-line at 10.09 s, so no loader line says `eq` is version 9: the id 7 and id 8 lines (new in version 9) and the door's 178208-byte move do. Figures are of the 83 frame-call windows wholly inside a page-up stretch; the metering reads 0 to 2,399 because bands that do not run are not metered (2,356 to 2,399 with 4 sections running); the effect lines cover 12 periods only. Notes under "## Step 7" |
| eq v9, worst case (WR-01; the master, place 16, 122 s in the log, 2026-11-28 log 04.20.08) | 87,599 / 3,032 to 60,758, **11 over** in 6 of 15 periods (87,599 with 1 over at 8 sections most; 82,091, 81,777, 81,213, 80,863 with 3, 2, 2, 3 over in the periods holding the 10-section windows); metering 488 to 2,402 on average, 9,305 most | all 25 eq frame-call lines: avg 1.84 ms, most 11,531 us; paint refusals: 0; no `is left out` | The owner: "pass i think" (UAT test 10). Recorded as an issue (gap G-07-10): the declared 80,000 does not hold. Diagnosis in `.planning/debug/eq-worst-case-cycles-over-budget.md`. Notes under "## Step 7" |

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

## Step 6 (version 8, built 2026-11-27, on the unit 2026-11-27)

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

**On the unit, 2026-11-27 (version 8, synth 5, one session of 204 s in the log; the page of eq up from 46 s to the end).**

What the owner said, in his words: "The frequency sweeping needs to be more fine, for all bands and band types, if we can implement acelleration so the more you turn the faster it sweeps, and the less you turn the more fine that would be good, screen looked fast and responsiveness was good"; and then: "all the tests passed by the way, controls, and lfo behaviour, on off states etc". That is all he reported. He did not go through the steps one by one, so what is below as "seen" is his one-line report that the tests passed (controls, LFO behaviour, on and off states), not an item-by-item account. On where the base's "eq" title stands he said: "its right in the middle of the top of the screen, slightly justified above the filter tiles". So it sits in the middle at the top, a little above the band corners; he did not say it touches the top labels, and nothing more is recorded here. His remark that the screen looked fast and responsive is the feel; the figures are from the log.

**PAGE-06 (measured from the log, with the page up).** Thresholds proposed in RESEARCH (assumed, not the owner's):
- eq frame call average at most 2 ms: **met**, 1.15 ms (9,090,181 us in all over 31 lines of 256 calls), least 548 us, most 10,105 us. v7: about 1 ms, 0.7 ms least, 8.3 ms most. The first line after the page came up (130,605 us over 256 calls, 14 least, 2,822 most) covers a window that began before the page, so it is left out; with it the average is 1.13 ms over 32 lines and the least is 14 us. The most (about 7 to 10 ms in a few lines) counts what higher threads took meanwhile, as v6 and v7 saw.
- at least 99% of frames at 1 interval: **met**, 99.6% (255 of 256) in the two `frame cost:` lines of screen 77 wholly with the page up (the third, at 46.96 s, began before the page and is left out; with it 382 of 384, 99.5%). The one frame at 3 intervals shows `ours` 35,261 us for every pack's frame work together in that window, 37,228 us of work in all. **Only these two lines exist for the page**: the base wrote 7 `frame cost:` lines in the whole session, none after 51 s, so about 4 s of frames were counted, not the 158 s the page was up. The frame-call lines do cover the whole time.
- no paint refusal: **met**, 0 `paint: 'eq' ... refused` lines in the session.
PAGE-06 thresholds are all met by these figures. It rests on the frame-call lines for the time and on 256 frames for the share at 1 interval.

**Audio, for comparison with v7** (no audio code changed in this phase): `effect: 'eq' this period`, four lines in the session: most 54,462 (before the page, 44 s), averages 40,966 to 42,620, 0 over. v7 was 62,818 most and 25,904 to 26,423 on average, for different settings: here 3 to 7 sections ran (the eq's own lines say 5 sections at 37,613 to 41,349 on average, 3 sections at about 23,400), v7 had 3. At 3 sections the split reads 23,400 to 23,500 filtering, like v7's. So the audio cost is the settings' cost, not the page's. Declared 80,000; 0 over.

**PAGE-03, PAGE-04, PAGE-05 as the owner saw them.** the owner's report: the tests passed, "controls, and lfo behaviour, on off states etc". That covers, in his words, the controls and the LFO behaviour and the on/off states; he gave no detail (no word on the readout time of 1.5 s, the greyed gain, N/A, the look of OFF or SWITCHED OFF). Whatever the log shows: eq's page was on the screen (`its page is on the screen for place 4, switched on`). The gesture lines are the first 64 and then stop (the base's cap shared by all gesture lines), so they show only: band 4 two clicks (q 2, then 3), press+turn through the kinds of bands 4 and 1, and 69 lines of shift+turn on band 1 at kind 4 (HP 36) with gain 0 throughout. **D-13 as the log shows it:** on a cut (HP 36) the shift+turn left the gain at 0 on every line, which fits the gain being kept; the log does not show the greyed readout, and the gain was 0 already. **No `held:` or `shift+click:` line is in the log**, because the cap of 64 gesture lines was used up before; so the log neither shows nor contradicts the held band, the shift+click or the effect switched off. The input lines show eq took 5 down, 5 up and 103 turns by 114 s. No `is left out` for eq: the larger pack (40,320 bytes) was placed at 0x85129a74 (400 places moved).

**Not tried or not reported:** the item-by-item readings of steps 2 to 5; the heavy case of 10 sections; the effect switched off (no log line; the owner's "on off states" is all there is); a second layout or synth. The log of the unit stays in the session scratchpad; nothing of it is in a repository.

**Follow-up asked by the owner from the v8 run (not part of step 6, not built):** the frequency sweeping needs to be finer, for all bands and band types, and the turn should accelerate: the more he turns, the faster it sweeps, and the less he turns, the finer it goes. To plan as its own piece of work.

## Step 7 (version 9, built 2026-11-27, on the unit 2026-11-27)

Sound-reactive animals on the T3 page's middle (phase 7): one animal for each band's kind, drawn by us and painted over the page, reacting to what its band does to the sound. Built and checked on the Mac, then tried on the unit (below); the owner looked at the sheets (plan 07-06, 2026-11-27) and kept everything as previewed (the Decisions row "Animals (step 7, asked 2026-11-27)" holds his answer and the twelve values in force); he copied the pack himself (plan 07-07). The frame-time pass line plan 07 checks against: the eq frame call at most 2.5 ms on average, at least 99 percent of frames at one interval, no paint refusal. No animal was redrawn, so no sheet needs a second look before the copy.

- **The animals (D-01 to D-03).** 14, one for each kind a band offers, in the band's weight class (ours: each of the ten that are not the band's main animal is 0.6 to 1.5 times its main one's rest box). Blue: whale (low shelf), elephant (HP 6, 12, 24 and 36, one animal whatever the slope, D-02), rhino (notch). Ochre: tiger (bell), zebra (notch), lion (band-pass), bear (low shelf). Grey: rabbit (bell), hedgehog (notch), cat (band-pass), squirrel (high shelf). Red: bird (high shelf), bat (LP 6, 12, 24 and 36, one bat), butterfly (notch). Each has its own four-frame action in three strengths, all in our own drawings in board O's style: the whale sprays, the elephant trumpets, the rhino stamps, the tiger crouches, the zebra kicks, the lion roars, the bear rears, the rabbit hops, the hedgehog bristles, the cat arches its back, the squirrel flicks its tail, the bird tweets, the bat flaps, the butterfly beats its wings. `gen_animals.py` makes `eq_animals.h`: `ANIMAL_STROKE` 1.5 px, 13 poses an animal (rest, build, peak and settle at strengths 1 to 3, two pop frames, BIG for the six whose kind has a gain: whale, tiger, bear, rabbit, squirrel, bird).
- **Where they stand (D-04).** Anchors at x 172, 228, 282 and 334; ground animals with their feet on row 159 (the dashes on 160), fliers (bird, bat, butterfly) at y 108; every mask inside x 124 to 367 and rows 60 to 161. `WHALE_LIFT` 0: the whale stands on the line (board O floats it about 34 px; the lift-34 pages compare).
- **The metering (D-05 to D-08).** In `eq_block`, for each band, the strided peak (every fourth frame) of the difference between the band's output and its input, over a window of 16 blocks, handed over as one word a band a place (`eq_meter_hand`); it reads the sound and never writes it: the sound is bit-identical to version 8's (`EQ_V8_SUM`). The cost (`Eq.meter_cycles`) is the fourth figure of `cost_count`, written on the `op1f_log` id 7 line (`eq: metering, 1024 calls: ...`).
- **The reaction (D-09 to D-12).** Three strengths by -48, -30 and -12 dB of change below full scale (`EQ_T1` 267,165, `EQ_T2` 2,122,169, `EQ_T3` 16,856,984); a loop of rest, build, peak and settle ticking every 120 ms (`EQ_TICK_MS`) from the frame function's `now->ms`; the level falls to three quarters every 17 ms frame (about a quarter second to go quiet); an animal always finishes the loop it is in; a cut counts like a boost (the change is compensated by `EQ_COMP_Q8`, 10^(12/20) on a -12 dB bell).
- **States (D-13 to D-16).** A band held off: no animal, only the ground line. The effect switched off: all four hidden, SWITCHED OFF. While a corner shows a gain readout, its animal (if its kind has a gain) stands in its BIG pose (about 1.2 to 1.3 times) and the loop goes on underneath. A kind change by press+turn that changes the animal pops it in: squash, overshoot, rest, 70 ms each (`EQ_POP_MS`); a load, a reset, a hold or the page coming up changes it at once with no pop.
- **The tuning line (id 8).** Every 256 frames with the page up, when a band moved: `eq: 256 frames of place N: most .../... dB, moving .../..., strength 3 .../...`, in band order blue, ochre, grey, red, 128 lines at most. The thresholds, the tick, the fall-off and the pop are first values to tune from it.
- **Cover.** `COVER_BITS` 4 (at 8 the projection for 14 was 180,863; limit 160,000): 130,354 cover bytes for the 14. `sizeof(Eq)` 2,592 (limit 4,096). `eq_process`'s `LINK` 0x198 (408 bytes; limit 512). The pack: `out/eq.pack` 178,208 bytes, SHA-256 first 8 hex `b4232047`, version 9, 80,000 cycles declared, builds with only `op1f_*` names undefined; `publish_check.py --forms-only` answers 0.
- **Test letters.** `tests.cpp` N. to R. (the metering against the double reference, the neighbours, what reads 0, the tones at fs/4 and fs/8, the sound against version 8's, `sizeof(Eq)`, the window); `tests_page.cpp` S. (the animals: end to end, each animal's drawing and action, the roster, the scene, the unpack), K. (the roster: the animal each kind of each band gets, and what it paints), V. (the strength at each threshold, the cut compensation), M. (the fall-off and the loop's 120 ms ticks), H. (the states: bands held off, the effect off, the animals standing) and F. (the pop and the BIG pose).
- **The pictures (session scratchpad only, never a repository).** `$SCRATCH/p7-preview`: `animal-NAME@2x.png` for the 14 (first row REST, BUILD 1 to 3, PEAK 1 to 3; second row SETTLE 1 to 3, the two pops, BIG), `roster@2x.png`, `silent@2x.png`, `playing@2x.png`, `animals-gain@2x.png`, `animals-off-band@2x.png`, `animals-effect-off@2x.png`, each with a 1x twin; `$SCRATCH/p7-preview-lift34`: `silent` and `playing` with the whale lifted 34 px. They are made by `/tmp/eq_page_tests --preview DIR`, then `sips -s format png`.
- **Known, listed for the owner.** The whale's BIG pose and the lion's roar arcs (bands 0 and 1) touch about x 200, y 146 when the whale shows a gain readout while the lion peaks at strength 3 (18 adjacent pixel pairs, found with a throwaway program in the scratchpad; the whale's pop frames and the lion's settle pose meet by 2): plan 04 thought it fixed, plan 05 reported it; the owner was offered a fix at plan 07-06 and did not ask for it, so it stays as it is, a known and accepted item, not fixed; the cat and the hedgehog are 1.47 times the rabbit's width, at the top of the weight class.

**What ran, and where (before the unit run).** On the Mac only. The generators are deterministic (`gen_animals.py` twice, `cmp`; `gen_glyphs.py` leaves `eq_glyphs.h` unchanged). `tests.cpp` and `tests_page.cpp` end "0 failure(s)" at c++14; the c++11 guard passes. The card says version 9 (`0x44524143, 64, 10, 9`). Before plan 07-07 nothing of step 7 had been copied to the unit; the unit run is recorded below.

**This is not proof (on the Mac).** A Mac test, a build and a sheet say nothing of whether the unit's animals look right, react right to real sound, or are fast enough, nor of what the metering costs there. The sheets use the base's blend on black; the unit's screen may look different. What the unit's log and the owner's one line showed is set out next; the thresholds, the tempo, the fall-off and the pop stay first values until the owner asks for a version 10.

**On the unit, 2026-11-27 (version 9, synth 2, place 1; the log's own clock reads 2026-11-28 03.46 to 03.51).** the owner copied `out/eq.pack` (178,208 bytes, SHA-256 `b4232047881fe7ae6330735e0e2125cb51a03de70dda368b082a3a4145782fe1`) and sent the zip. It holds four log files: an earlier boot (the 01.03 file, to 538 s, no version 9 lines in it), the boot of the 03.42 file (to 210 s: it shows `eq` at version 8 and the door moving `eq.pack`, 178208 bytes, replacing 40320, into place at 208.6 s), and the version 9 session, which is the next boot, in two files (10.09 s to 320.1 s, then 321.2 s to 632.6 s: 622 s of log). The page of eq was up for 388 s of it (36.2 to 49.9, 52.2 to 134.5, 145.2 to 148.4, 160.0 to 332.5 and 516.7 to the end), with the effect switched off at 330.5 to 332.5 s and 516.7 to 518.0 s (the page up, `switched off`). **The log does not show `eq` loaded at version 9:** boot 2's file begins mid-line at 10.09 s, so the loader's and the cards' lines for `eq` (and any `is left out`) are not in it. That `eq` is version 9 rests on the id 7 and id 8 lines, which only version 9 writes, on `effect: 'eq' has 4096 bytes` (the 4,096-byte instrument, `sizeof(Eq)` 2,592 in its limit), and on the door's move of the 178,208-byte file. No `paint:` line at all (so 0 refusals), no `is left out` line anywhere in boot 2.

What the owner said, in his words: "everything looks as expected". That is all he said about the run. He did not go through steps 2 to 8 one by one, so none of the items below is recorded as seen item by item; where "reported as expected" stands, it is that one line and nothing more.

**ANIM-03 (the metering's cost and the declared 80,000), measured from the log.** The `eq: metering, 1024 calls` lines (id 7, 54 of them): 0 cycles on average when no section ran (2 lines), 431 to 1,889 when fewer than 4 sections ran on average (16 lines), **2,356 to 2,399 cycles on average with 4 or 5 sections running** (36 lines), most 788 to 8,467 (spikes of 7,000 to 8,467 in 15 of the lines, otherwise 2,800 to 4,000 with 4 sections). RESEARCH's estimate was 1,200 to 1,500; plan 07-02's listing bound for four running bands was about 2,050. So the metering costs about 1.6 to 2.0 times RESEARCH's guess and about 15 percent more than the listing bound, 2.4 of the 80 thousand (3 percent). **The effect's most:** `effect: 'eq' this period`, 12 lines (the base wrote none between 157 s and 519 s), most **66,058** (at 523.8 s, 3,025 calls, average 41,284), the other periods 5,180 to 53,222; averages 3,228 to 42,403; **0 over** in every line. That is under the declared 80,000 and under the ceiling 84,000. **What this does not cover:** the stretch of heaviest use (about 160 to 330 s, 8 sections running at times) has no `effect:` line. For it, the `eq: 1024 calls` lines give the audio side: sections up to 8, filtering (which includes the metering) up to 68,335 most, setting up up to 11,162 most; the largest sum of the two most figures in one line is 76,983 (at 208.9 s), which would come to about 80,000 only with the base's own 3,000 or so added and both peaks in one call, which no line shows. The base did not switch eq off for cost at any time. **ANIM-03 is met on the lines the log has (the most 66,058 is under 80,000, 0 overs), with the coverage gap above:** the worst case of 10 sections was not seen and the heaviest stretch is shown only by the eq's own lines.

**Frame time with the animals (success criterion 4), measured from the log with the page up.** The 83 `cards: 'eq' frame call` lines whose 256-call window lies wholly inside a stretch with the page up (a window starts at the previous line; the ones that began before the page came up are left out, as at version 8): 51,298,287 us in all, **average 2.41 ms** a call (S / (256 x 83)), least 984 us, most 32,950 us. Against version 8's 1.15 ms average, 548 us least, 10.1 ms most: **about 1.26 ms more**, above RESEARCH's guess of 0.4 to 0.8 ms. How it is made up: a page with all four animals at rest costs about 1.5 ms a call (1,526 to 1,533 us at 612 to 630 s; the least in a window was 984 to 2,986 us, against 548 us at version 8, so the painting of the four animals is paid in every frame, moving or not); with the animals working it is more: windows average 1.5 to 4.1 ms (2.00 ms over the 20 windows of 36 to 135 s, 2.66 ms over the 38 of 160 to 332 s, 2.37 ms over the 25 of 516 to 632 s), 28 of the 83 windows above 2.5 ms and 21 above 3 ms. The few high "most" figures include what threads of higher priority took meanwhile (as at versions 6 to 8). **Responsiveness:** five `frame cost:` lines (screen 77, 128 frames each) fall wholly inside a page-up stretch: 128/128/127/128/128 frames at 1 interval of 640, **99.8 percent (639 of 640)**; the one frame at 3 intervals is in the 56.6 s line. The base wrote only 18 `frame cost:` lines in the session and the five that count cover about 11 s of the 388 s with the page up, at 38 to 59 s and 318 s: none covers the busy stretch, so the share at one interval while the animals work hard is not measured. **Paint refusals:** 0 (no `paint:` line).
- **The pass line of the "Animals (step 7" row** (the eq frame call at most 2.5 ms on average; at least 99 percent of frames at one interval; no paint refusal): average **met, narrowly** (2.41 ms; a margin of 0.09 ms, and the busy stretches were above it); frames at one interval **met** (99.8 percent) **on 640 frames only**; paint refusals **met** (0). The frame-time pass is met on these figures. It is a thin pass: it rests on a mix of quiet and busy windows in which the busy ones are over the line, and on five 128-frame samples. The owner did not say the screen felt slow ("everything looks as expected" is all he said). No fallback is needed on this evidence; if a longer or busier run puts the average over 2.5 ms, RESEARCH's fallbacks are the trimmed boxes, no accent call for a still animal and base 33's held page (a gap plan, `/gsd-plan-phase 7 --gaps`, then a new run). Not built here.

**The levels (id 8, 55 lines, a line is written only when a band moved), per band.** Most level (3 dB steps below full scale; -99 reads 0; very small levels read as low as -147), frames at strength above 0 ("moved", of 14,080 frames a band) and frames at strength 3:
- blue: most -75 to -12 dB when it read anything; 4 windows at -99; moved in 34 of 55 windows (2,895 frames, 20.6 percent); strength 3 in 2 windows (11 frames).
- ochre: most -45 to 0 dB; moved in 48 windows (6,494 frames, 46.1 percent); strength 3 in 12 windows (993 frames).
- grey: most -57 to -12 dB; moved in 43 windows (3,682 frames, 26.1 percent); strength 3 in 1 window (6 frames).
- red: most -75 to -24 dB; moved in 33 windows (2,344 frames, 16.6 percent); strength 3 in none.
Where a band's most was -51 dB or lower (62 band-windows), it moved in none of its frames, and the lowest most with any movement is -48 dB, as `EQ_T1` (-48 dB) says. The log cannot say what was playing or which band the owner was boosting, so "grey and red rarely loud" may be the sound and not the thresholds.

**A proposal for version 10 (not built; nothing here is asked for, the owner said everything looks as expected).** Keep `EQ_T1` (-48 dB) and `EQ_T2` (-30 dB): the quiet bands stayed still and the middle strength is reached (most -30 or louder in 9, 30, 6 and 6 windows of 55 for blue, ochre, grey and red). Keep the 120 ms tick, the fall-off and the pop: the log cannot judge them and the owner did not ask to change them. The one value the log questions is `EQ_T3` (-12 dB): strength 3 was reached by ochre in 12 windows but by blue in 2, grey in 1 and red in none, so with this material the big reaction belongs to one band. If the owner wants all four to reach it, try -18 dB (windows at -18 or louder: blue 3, ochre 17, grey 1, red 0) or -24 dB (4, 24, 2, 2); even at -24 dB the red band would rarely show it, so a red band that never looks big is better judged on a sound with more treble than by a threshold. The metering's cost (2.4 thousand cycles with four sections) and the frame time are not reasons for a version 10 on this evidence.

**What the owner saw, item by item: not reported.** His one line is the whole report; the log shows the following where it shows anything.
- ANIM-01 (the four standing on the line at their spots): reported as expected, by his one line; the log cannot show a picture.
- ANIM-02 (swaps within each band, HP and LP slopes one animal, the pop): reported as expected, by his one line. The log has no help: its gesture lines stop at 64 (the base's cap), all of them shift+turn on band 4, kind 0, gain 1 to 16 and back to -21 and -9, no press+turn line among them (first 64 lines at 55.0 to 59.1 s); 'eq' took 13 down and 13 up, 709 turns by 598.9 s.
- ANIM-04 (louder bigger at the same tempo, the loops, the tempo's feel): reported as expected, by his one line. The log shows the louder-bigger side only as levels (above); the 120 ms tempo and whether 120 ms a frame feels right (his step 8) are not in it.
- ANIM-05 (silent and 0 dB bands still, a band held off, the effect off without animals): reported as expected, by his one line. The log agrees for silent and idle bands (the metering reads 0 cycles with no section running; no band moved at a most of -51 dB or lower) and shows the effect switched off twice with the page up (330.5 and 516.7 s; the chain line reads `k0 eq off`); no `held:` line is in it, the gesture cap having run out.
- D-06 (a cut moves like a boost): not shown by the log (no gesture line beyond the first 64) and not described by the owner: not tried or not reported.
- D-15 (the gain growth): the same, not reported; the 64 gesture lines show a gain turned to 16 and to -21 on band 4, nothing about the size of the animal.
- The two behaviours in `eq.cpp`'s glue that the Mac does not compile (no pop on a shift+click or a loaded sound; the animals following the shown place's sound): reported as expected by his one line, not shown by the log. Only place 1 (synth 2) ever shows eq's page in the log, so the second-place test of step 7 was not run, or at least left no trace; a sound without eq was loaded on synth 2 at 137.9 s and eq was picked again at 144.7 s, with no `shift+click:` line.

**Open after this run:** nothing blocks closing ANIM-03 or the frame-time pass on these figures. Left for the owner, if he wants it: the `EQ_T3` question above (a version 10); a longer run with sound and heavy turning if he wants the share at one interval measured over the busy stretch; the second synth place. The log of the unit stays in the session scratchpad; nothing of it is in a repository.

**On the unit, 2026-11-28 (version 9, the worst case of WR-01, eq on the master, place 16; log 04.20.08, 122 s).** the owner ran it at UAT test 10 and sent `op1-field-logs-2026-11-28_04.20.08.zip`; his words: "pass i think". The log says the declared 80,000 does not hold: 15 `effect: 'eq'` lines, most 87,599, 11 overs in 6 periods. The periods that hold the two 10-section windows (74.4 and 80.4 s) read 80,863 to 82,091 with 2 or 3 overs each; there the setting-up most plus the filtering most is 80,705 and 80,858. The 87,599 (54.5 s) ran at no more than 8 sections, during frequency turns and tape writes: the eq's own most at 8 sections is about 72k, so at least 12k of that call came from outside the eq (the base times wall-clock cycles). The gesture lines stop at the cap of 64 at 46.8 s, so the kinds during the over periods are inferred, not read. The zip's other new files (03.57 and 04.04, the earlier boot's tail at 707 to 1,085 s) have 10 eq effect lines, most 20,875, 0 over. The audio thread's load stayed at 34.5 percent average and 41.6 percent peak; an over counts only against the declaration. Diagnosis (Mac probes and a Blackfin listing, nothing on the unit): a fade start works out both `b.c` and `b.o` again (about 6k) in the same call that first filters 10 sections, and the version 9 metering adds about 2.4k a call to an 80,000 set before it existed. Recorded as UAT gap G-07-10; the fix takes version 10. The log stays in the session scratchpad; nothing of it is in a repository.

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
