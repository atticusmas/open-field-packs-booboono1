# open-field EQ: where the work stands

Written 2026-11-26; step 4 built (not yet tried on the unit). Read this first in a new session, then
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
| Band ranges (steps) | blue 14..111 (30–495 Hz), ochre and grey 48..222 (80 Hz–12.2 kHz), red 159..231 (2–15.8 kHz) |
| Q presets | As the spec: bell/notch/band-pass 0.5, 1, 2, 4; shelves 0.5, 0.7, 1.0, 1.4 |
| Cut resonance (my choice, tune by ear) | Last section's Butterworth Q × 1, 1.5, 2.5, 4, capped at 8 (flat, mild, strong, extreme) |
| Smoothing | Type changes crossfade over 16 blocks (23 ms), one band at a time (others wait their turn); corner glides 1/8 of the way per block; Q also at most 1/64 preset a block (93 ms a click); gain also at most 0.125 dB a block (0.28 s for 24 dB) |
| Step 4 gestures (asked 2026-11-26) | Started in step 4: shift+turn gain, click next Q, press+turn kind. Hold (on/off) and shift+click (reset) in step 5 |
| First Q preset | Index 1 (bell Q 1, shelf Q 0.7). First frequencies: blue 56 (101 Hz), ochre 111 (495 Hz), grey 159 (1.98 kHz), red 207 (7.9 kHz) |
| Headroom | Between two bands that run, held at 2 FS (2^27 internal); output at FS |

Only blue and red offer cuts, so the worst case is 3 + 1 + 1 + 3 = 8 filter sections, not the spec's 12.

## Files here

| File | What |
| --- | --- |
| `recipe.json` | The pack's recipe. Sources by absolute path. Version 4: effect `eq` on nitro, 4 values (blue, ochre, grey, red: the frequencies), 80,000 cycles declared in the recipe (from the v6 fade measurement; v6 itself was built with 84,000), 4,096 bytes of state a place; input `eq_input`; keeps ask `eq_bands` in synth, drum, master |
| `eq.cpp` | The effect: `eq_process` builds 4 `EqSet` from the values and the place's setting words, calls `eq_block`. Input function notes gestures; frame function reads/writes `eq_bands`, applies gestures to the place whose page is up, paints a plain 4-column page (freq, kind, gain, Q) |
| `eq_filter.h` | All the filter code, shared by the pack and the tests (see "Filter design") |
| `eq_tables.h` | Made by `gen_tables.py`: g = tan(πf/44100) for 232 steps in 2^30ths, cut 1/Q in 2^29ths, reciprocal seeds. Don't edit by hand |
| `gen_tables.py` | Writes `eq_tables.h` |
| `tests.cpp` | Tests on the Mac against a double-precision reference (A–H, below) |
| `eq_card.s` | Made by the pack tool from the recipe. Don't edit by hand |
| `out/eq.pack` | The last built pack (version 7, step 5, 26,324 bytes, SHA-256 `b13b021e…`, 80,000 cycles declared): adds hold (500 ms, no turn, no shift: band off/on; the click that ends it is not a Q) and shift+click (band's first settings, frequency via `op1f_param_set`) |

## Commands

From `~/open-field`. The pack tool refuses to overwrite: delete the old card or pack first.

```bash
python3.12 -I ~/open-field-eq/gen_tables.py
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
