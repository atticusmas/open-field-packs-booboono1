# insert: where the work stands

Read this first in a new session, then `README.md` (this folder) and the top `README.md`. Written 2026-12-04; the handover for the next session is "What still needs to be done" near the end.

## The goal (The owner's words, condensed)

An open-field pack for his OP-1 Field (OS 1.7.3): an insert FX slot on tape tracks, like a slot in a DAW's FX chain. Stages: (1) a hook that does nothing, (2) halve one track's level, (3) a slot with one simple effect (a low-pass) plus a page to pick track and amount, made so other effects are easy to add. Stop after each stage so he can test on the unit. Explain terms before using them; report user experience and technical accuracy separately. TimeShaper was not a priority at first; see "The new direction". Tracks 5-8 need a change to Faust's "8 tracks"; left for later.

**All three stages are built.** Version 5 (stage 3) is on his unit, started without errors, and its page works there; its full test was interrupted by a ZooQ/fx train bug (below), which turned out not to be insert's.

## Where things are

| What | Where |
|---|---|
| This pack | `~/open-field-projects/open-field-packs/insert/` |
| The repo | private `booboono1/open-field-packs`, branch `main` (no `stable` yet: the owner says nothing is stable) |
| Build | from the repo's top: `python3.12 -I build.py --open-field ~/open-field insert` (`--make` rewrites the card and table; `--keep` puts the pack at the top, only for a pack tried on a unit) |
| Tools of this work | `insert/tools/` (below) |
| Old copy, superseded | `~/open-field-projects/track-insert` (stage 1 only; can be deleted) |
| Upstream | `~/open-field` is a checkout of LaP0573/open-field (never push there). Faust's packs: LaP0573/open-field-packs |
| Emulator | `~/open-field/emulator` (op1emu), the owner's own firmware image `~/open-field/unit/install-folder/open-field-os.ldr`, stock image `~/open-field/emulator/disk/upgrade/firmware/blackfin/bin/os.ldr` (SHA-256 `d134eb1a...`) |
| ZooQ bug handoff | `~/open-field-projects/zooq-fx-train-tape-switch-bug.md` |

## How it works (short)

- One jump at the entry of the tape mixer `0x8f01f4e0` (its one caller is `0x11a0829a`, which "8 tracks" redirects, so both run). At that point the resampler has written each track's output (from `0x8f01e3ec(0)`: 128 words a track, left then right; the base depends on a mode word, so it is asked every block) and the stereo sums `0x119027a0` / `0x119028a0`, which are exactly the saturated sum of the four outputs (proven bit for bit on the emulator, 14,206 blocks). Outputs are after level and pan.
- Mix: cheap path `sum += wet - dry`; when any sum or wet sample is within 6 dB of full scale, the exact path rebuilds the saturated sum. Track outputs are only read (they stay dry).
- Valve: blocks late by more than 32 blocks net (gap > 590,000 cycles each) glide all slots off until a knob is turned.
- Effects: `fx.h` (the interface), `fx_lowpass.h` (Simper TPT state-variable, 12 dB/oct, Q 0.7-8, internal 18 dB headroom, rounded products, coefficients glide per sample), `fx_level.h`. `EFFECTS[]` in `insert.cpp`: add new ones at the end (tapes keep effects by number). `gen_tables.py` writes `fx_lowpass_table.h`.
- Page: in tape mode a short press (< 350 ms) of help opens/closes it; held, help shows the stock overlay. While help is held the firmware reports mode 10, so the page is opened from the frame function once the mode is 2 again, retried until up. Red: effect; blue/ochre: the effect's values; grey: amount. Kept per tape in the tape's JSON as `insert_fx`: `[1, type,a,b,amount x4]`.
- Shift+Tape (tape list), Shift+Help (`tune`), Shift+Lift (lifts!) are taken; a Tape tap was rejected because people press Tape to get to tape mode.

## What was tried

| Version | Emulator | Unit |
|---|---|---|
| 1 hook | bit-identical sound, sums proof | ran 27,556 blocks, same count as 8 tracks |
| 2 half | wrong on clipping mixes (-27 dB) | never installed |
| 3 exact + glide | 0 wrong in 766k blocks | tests passed; froze once under a heavy patch (overload, T4 on, crackle); a later log shows 35 late blocks at tape start, 29 over by at most insert's 19 us: insert can tip a full unit |
| 4 cheap path + valve | 0 wrong; valve closes at 75 %+ burn, not at 60 % | 7 min 20 play, valve never closed, ~3,600 cycles avg (0.6 %) |
| 5 slot + low-pass + page | 0 wrong (77k blocks); filter bit-identical chip vs Mac; one LP 9,100 avg / 13,500 peak cycles, four LP 25,300 / 33,800 (4.4 / 5.8 %) | page opened, effects set and kept per tape; cost seen 11,000-26,000 cycles a block with several slots (log lines `insert: effects ...`) |
| 5, unit test (2026-12-04 morning) | | passed. Four low-passes 21,900 avg / 33,700 peak cycles (3.8 / 5.9 %); three 17,000 avg. The exact path ran (41 and 22 blocks), nothing heard. Settings kept over two restarts and a tape switch (a tape without slots loads empty). Valve never closed. The owner: sweeps, resonance, switching and a take recorded with an effect on all sounded fine |
| 6 mark, defaults, reset, log values | mark right of the track number; screen 27 in all four tape styles; shots of every change; 70 s random session with hazard checks: none in insert | passed (2026-12-04): the owner: the mark reads well and stays clear with tracks 5-8, resets and shift+red work, no clicks. Log: new low-passes start open (96/0/64), values back at their start after turns and clicks, four slots 18,100 avg / 26,900 peak cycles (3.1 %), valve never closed. Once a 30 ms frame call with the page open (v5 had 19 ms): likely the tape save |

Bugs found and fixed along the way: clipping mix (v2), short glide (v2), counter races, a valve that would close falsely after ~3 min (clock 581,007 vs 581,000), half of help presses lost (`ms | 1` wrap), a DC offset at low cutoffs, rough cutoff sweeps.

## The 2026-12-04 scare (not insert)

After a tape switch tape 5 sounded quieter and thinner, even with every insert slot off and after a power cycle. Cause: fx train put a `nitro` wagon on tape 5's master (from zooq, which rides nitro, on tape 7's master) and saved it with the tape. Removing nitro fixed it. Handoff for a ZooQ chat: `~/open-field-projects/zooq-fx-train-tape-switch-bug.md`. Lesson for insert: it was hard to tell which pack changed the sound.

## The new direction (The owner, 2026-12-04, after version 6)

The owner wants the slot to hold **the effects of the unit's usual lists**: the open-field pack effects and the stock ones, plus **effects that show up only in insert** (insert's own, like the low-pass, and later a TimeShaper-like one, the idea this project started from). His decisions:

- **Pack effects first.** Then, separately, an emulator test of whether stock effects can run on a tape track at all.
- **Two effects a track, in a chain** (eight in all: the base's limit of hosted places). It needs a cost budget that refuses an effect past it, beside the valve.
- **Picking from a list, like Shift+T3**: a list of every effect by name; then all four knobs are the effect's values, and the amount moves elsewhere (e.g. shift and grey). **Show a mockup first.**
- **The TimeShaper-like effect: later, not now.** Decide after the hosting works.
- The cheaper filter (below) is shelved, not dropped: nothing of it was written. The hand-written loop that was planned: the steady-state loop in 14 instruction slots instead of the compiler's 19, bit for bit the same, load and store in parallel slots, a CSYNC behind it.

What open-field offers (read in `~/open-field/module/build_r6e_card.h`, level 8, and `docs/level-8.md`, `docs/layers.md`; nothing of it tried yet):

- **Pack effects can be hosted** with the base's API, as fx train hosts its wagons: `op1f_rack_list` (every registered effect: id, pack, its `Op1fEffect` table, what it rides), `op1f_rack_ready(card, which, id)` from the frame function (an instance at the pack's place `which`, 0 to 7, `OP1F_RACK_PLACES` = 8; its memory is made over a few frames: `OP1F_NOT_NOW` meanwhile), `op1f_rack_run(card, which, &run)` on the audio thread (64 frames, left and right Q1.31 changed in place; values `OP1F_RACK_VALUES` in the effect's own numbers or `OP1F_RACK_WORDS`). The base times each run against the effect's declared `cycles` and switches it off at that place when it goes over. 64 instances at most for all packs. Base 44's hosted pages: the effect's own T3 page for a hosted place and per-place settings (`OP1F_KEEP_HOSTED`, a JSON object of 44 bytes at most), as for a wagon; a host needs `op1f_rack_place`, `op1f_rack_kept`, `op1f_rack_page` and the mark `op1f_hosted_1`.
- **Stock effects cannot be hosted**: the API runs only effects that packs registered. The unit's own effects play only in a sound's slot and on the master. Running them on a tape track needs the firmware's effect objects reverse-engineered (to be tested in the emulator; may not be possible).
- **Cost.** The pack effects on the owner's unit (log, 2026-12-04) declare 23,400 (pump) to 84,000 cycles a block (4loop, chroma, cube, pong, skatter, squash, train, veffbode; syrup 80,000, lint 72,000, tune 70,000, veffgraindelay 56,000, veffrosion 36,000, flamingo 30,700, footage 30,500), and 12 more (ids 31 to 42, veffrrrr to zooq). 84,000 is about 14 % of a block; eight hosted effects could ask more than the whole processor. The budget should count declared cycles.
- Insert's own effects stay in `EFFECTS[]` and are not registered with the base, so they show only in insert's list.
- The tape's `insert_fx` keeps effects by insert's number. Pack effects must be kept by name (their ids change with the packs installed): a new `KEPT_VERSION`, reading version 1 too.

The owner, later the same day:

- **The effect's own page must be reachable from insert's page** (pick cwo, get cwo's page). What the base offers (read, not tried): base 44's `op1f_rack_page` shows a hosted effect's own page only as T3's page of a sound or the master that rides the host's *layer* (an effect of the host with `OP1F_EFFECT_LAYER`, as fx train's `train`). There is no helper to show it over a tape page. So: either insert draws a page of its own for any pack effect from its table (names, ranges, values: works now, not the effect's own picture), or the base needs a new helper (Faust's repo: never push there; a request or a local base would be the owner's call). Stock pages (cwo) belong to the firmware's effect objects: part of the stock test.
- **Use all 24 knob controls**: per knob turn, shift + turn, press + turn, shift + press + turn, press (click), shift + press. The base hands 61 to 64 as a knob's press and release, and makes a click (54 to 57) only when the knob was let go without a turn, so a turn while a knob is held reaches the pack between its down and up (read, not tried; the emulator's live view does not send a turn while pressed).

**Design rule (The owner):** insert's page and the effect's page are separate. Insert's page holds only the chain (picking, amounts, bypass, order) and may use all 24 knob gestures. **From it, the effect's own page opens** (the stock page, e.g. cwo's, or a pack effect's own page), and there insert takes nothing but a way back (a short help press), so an effect that uses more than four controls keeps all of them. Reaching the effect's own page for an instance on a tape track is therefore the core of the work. Proposed (not yet agreed): the emulator test of stock effects comes first, and asks three things: can a stock effect be made and run on a tape track's audio; can its own page be opened from insert's page; do its knobs there move the tape's instance and not the sound's effect.

## The stock test, part 1: the sound (2026-12-04, emulator only; branch `stock-spike`)

Faust's `fx train` (github LaP0573/open-field-packs, MIT; read in the scratchpad, `fx train/build_r6c_chain.cpp`) already builds the unit's own effects as wagons. Insert's spike does the same for a tape track's slot:

- Build: the type's constructor into 512 bytes of our own (`CTOR[]`: delay `0x8d5061fc`, grid `0x8d508984`, punch `0x8d50f8f0`, phone `0x8d511ac8`, nitro `0x8d50822c`, cwo `0x8d50256c`; terminal by the factory's own sequence, vtable `0x840ae684` and five array constructors), then init `(vtable + 0xc)(this, 0)`, on the display thread; a new type is built at the frame after the old one was unpublished, into the other buffer.
- Run: `(vtable + 8)(this, left, right, words)` on the audio thread, the eight words each a value shifted left by 16 (defaults from `content/op1_factory.json`). Delay and cwo read entry 0 of a pointer table (`0x84ad0700`, `0x84ad06f8`) and nitro three static words (`0x080266e8`): pointed at our own region (512 KB a track, heap 0 via `0x8fcc5a68`) around our call and put back after. Spring and mother take their region base from immediates that fx train's code patches replace: not possible beside fx train without its cooperation; left out.
- Emulator (noise on the tapes, track 1, amount 100 %): all seven built and ran 4,480 blocks without a fault; each changes the sound its own way (delay first differs 0.25 s after the start, its echo; punch brings the mix down 5.5 dB, cwo up 2 dB). Insert's whole cost a block, average: delay 17,100, terminal 21,700, grid 25,600, nitro 30,400, cwo 31,700, phone 34,000, punch 71,100 (about 5,000 of it insert's own); fx train measured the same types alike.
- Not yet tried: beside the unit's own instance of the same type playing (a sound's or the master's effect), several tracks at once, the unit, the effect's state on a stop (`fresh`).

Part 2, still open and the hard one: **the effect's own page** for such an instance. fx train gets a stock page only by making a wagon the sound's own effect (stock's slot: its type word, eight words at `0x119036e0 + 0x20 slot`, its on byte, the object at `0x84a03c84`), so stock's page and knobs edit it. A tape track has no such slot.

## The stock test, part 2: the page (2026-12-04, emulator, findings so far)

Tools in the scratchpad: a copy of the emulator whose `--watch` also logs reads (`core/emu_bus.h`'s `bus_read*` and `src/emu.c`; never put into open-field), and `--dump-at` for the firmware's memory to disassemble (bfin-elf-objdump reads Blackfin+'s new instructions as ILLEGAL). Disk: the emulator's own, without `fx train.pack` and `wagons.pack` (with them T3 shows the train).

- A sound's effect page reads the slot's eight words straight from the audio side's block, `0x119036e0 + 32 x slot` (synth) or `0x119039e0 + 32 x slot` (drum), once a frame (the delay's page: code at `0x8d515cf4`..`0x8d515d68`, `P2 = 0x119036e0 + (R7 << 5)`, R7 the slot), and keeps them as floats in its own object. One function serves synth and drum (`0x8d5159da` loads the drum's block). The master's block is `0x11903be0`.
- A knob turn on the page writes the word in the same block (delay: `0x8d511d86`); the controller works out where (`0x8c0cf6f0` synth, `0x8c0cf6e8` drum, by their immediates).
- The blocks' addresses are immediates in the code, not pointers: synth 5 code sites (`8c0cf6f0 8d4f641e 8d504bc0 8d515cea 8f00feb2`), drum 4 (`8c0cf6e8 8d4f4eee 8d5159da 8f00fc34`), master 8. None is within 64 bytes of fx train's 21 patches.
- So a stock page for a tape track's instance needs patches, all in the display and key code: (1) the page's read and the knob's write pointed at the track's words while insert's page asks for it, stock's block otherwise; (2) the effect's screen (`screen_of(type)`) shown in tape mode, which the tape's controller never asks for; (3) what a page animates from the effect's object (the delay's reels, input meters) pointed at the track's instance. (2) and (3) are not yet looked into.

Proof of concept (2026-12-04, emulator, branch `stock-spike`): **a tape track's stock delay page shows and works in tape mode.**

- The screen: the firmware asks the current controller (`0x8c0bcf04`) for its screen through the word +0x24 of its table (`0x8c0b2554`, the request; the base's own hook sits at `0x8c0b2578` and rewrites the answer to 77 only while a pack's page is up). The tape's controller is `0x849a8bc8`, table `0x8401023c`, +0x24 = `0x8c0c1ac8` (answers 27); the synth's `0x08018804`, table `0x84013828`, +0x24 = `0x8c0d5b24` (page 2: `screen_of(0x11904794[slot])`). Insert writes its own function into the tape table's word at run time (no code patch) and answers `screen_of(type)` (delay: 10) while the page is wanted, then calls the request with interrupts masked. Insert closes its own page first, so the base leaves the answer alone.
- The values: the page's update reads `block + slot x 32` every frame in any mode (180 reads in 3 s on the tape screen). Two table hooks at the 8-byte loads `P2 = 0x119036e0` (`0x8d515cea`, sum `0x4d2eefc1`) and `P2 = 0x119039e0` (`0x8d5159da`, sum `0x4672a8fc`) set P1 to the track's words less the block while the page is up (P2 is dead there and carries the jump to the room), so the page shows the track's values.
- The knobs: the sound's knob function `0x8c0cf6bc(this, knob, slot, delta, record)` moves the word with `0x8d511d24(delta, row, word)` and then saves the sound with `set_params` (`0x8d4f3b9c`): not usable. Insert takes the turns while the page is up and calls `0x8d511d24` itself: delta 16 bits, 1024 a step (the base's units), shift: `delta >> 4`; the row `0x840afe60 + type x 48 + knob x 6`.
- Shots: the track's values on the page (speed 16 against the synth's 22), blue and ochre moved them (range 125 to 31.25 ms, speed 16 to 07), a help tap went back to insert's page, and the synth's own delay page afterwards still showed the synth's values. The page ends when the mode changes (it would otherwise show the track's values on a sound's page).
- Not yet: the page's animation and meters (the reels, INPUT) still come from the sound's effect object; the other six types' pages and knob rows; fx train installed beside it; the unit.

Spike 7 (2026-12-04, emulator, branch `stock-spike`, recipe version 7): **all seven types' pages work for a tape track, beside fx train.**

- Grid and nitro drew nothing new at first: the page's update also reads the slot's effect type (`0x11904794 + 4 x slot`, drum `0x119047b4`) for the LFO's overlay and as an index after it (`R0 *= R6`), so with the synth slot's type (a delay) their values were scaled as a delay's. Two more table hooks at those 8-byte loads (`0x8d515d86` sum `0xbe65dd10`, `0x8d515a76` sum `0x1e57722e`; P0 dead there, carries the jump) point the read at a word holding the track's type. Left: if the synth slot's LFO aims at its effect and that effect is the same type as the track's, the LFO's words would show on the track's page.
- Shots, all seven: the page shows the track's values and four knobs move them through each type's own rows (screens: delay 10, grid 11, punch 12, nitro 14, cwo 15, phone 16, terminal 20). Nitro's second knob is bipolar (-32768..32767): a negative word is right.
- With fx train and wagons installed (the unit's set): the page, the turns, back to insert's page, the synth's T3 still fx train's train, the tape screen. Hazard checks: none in insert. Five patches in all (the tape mixer's entry and four in the page's update), none near fx train's.
- Not yet: the page's animation and meters (the delay's reels, INPUT, MIX) come from the sound's effect object, not the track's; T1 to T4 while the page shows keep the first track's page; spring and mother; the unit.

Spike 7 on the unit (2026-12-04, about 10:24 to 10:30; then version 6 put back): the stock pages of phone, cwo and grid opened from tracks 3 and 4 in tape mode, 618 knob moves went to the tracks' words, help went back every time, the page closed on a change of mode; cwo on two tracks at once and cwo with grid. Cost: tracks 3 and 4 together up to 88,000 cycles a block; one late block (`on_handle_buffer took 1456 us`), the valve stayed open. The owner found the ochre knob doing nothing on synth sound 3's effect pages (every type), also with open-field absent (a start with help held): **the cause was that sound's LFO aimed at its effect** (stock: the page shows the LFO's words, see the overlay found in the page's update). Not insert's. Found with a diagnostic build of version 6 that logged every knob turn and every change of the sounds' eight words (built from main, never committed; version 6 put back after). Lesson: before chasing a knob, look at the sound's LFO (T4); and an LFO aimed at a track's effect type on the current synth sound is the leak noted for spike 7.

## What still needs to be done (handover, 2026-12-04; updated mid-afternoon: A.1 and A.2 done, emulator and unit; the spike (SHA-256 `beef5310…`) stays on the unit; A.3's meter table done in the emulator (`21e30ea`, not yet on the unit))

State: the unit runs **version 6** (main, SHA-256 `9eaa0ccc…`). The spike is on branch **`stock-spike`** (recipe version 7, SHA-256 `f1ba5faa…`, built packs in the scratchpad are gone after a reboot: rebuild with `git checkout stock-spike` and `python3.12 -I build.py --open-field ~/open-field --make insert`). Go back to `main` afterwards; never leave the repo on the branch with uncommitted files. The owner said not to check in on each spike step; a unit install still needs him to press T1.

### A. Finish the spike (branch `stock-spike`), then try it on the unit

1. **Done (2026-12-04 afternoon, `stock-spike` 9c761d3; emulator, with fx train and wagons and without): T1 to T4 while a track's stock page shows.** The frame function, after it applies the page's turns, compares SELECTED_TRACK with `fxpage_track`: a track with a built stock effect gets its own page (`fxpage_open`: reads pointed at its words and type, its `screen_of` asked; a new type is a new screen), any other track ends the page (`fxpage_end`) and asks insert's page again (`reopen`, counted beside the help taps). Run: track 1 delay, 2 cwo, 3 low-pass, 4 off; T1 delay's page, T2 cwo's page, a turn moved track 2's word, T1 back to delay, T3 insert's page (low-pass), T2 there cwo in insert's page, red's click cwo's page again, synth mode the synth's screen. Also fixed: a change of mode ended the page twice (the local count was bumped and seen as new again the next frame). Hazards: none in insert (the `CSYNC` line at insert's address is the listing of CSYNCs, not a hazard). Not yet on the unit.
2. **Done (`stock-spike` 83c9fd5; emulator): the LFO leak.** The page's update reads the slot's type once into R6 (`0x8d515da0`, drum `0x8d515a90`) and uses it both for the compare with the LFO record (`[P5 + 0x24]`) and as the row index after it, so the two cannot be split. But R7 (the slot) is used after the type read only in the compare with `[P5 + 0x20]`, and both paths set it to 0 afterwards (`0x8d515e5a`, drum `0x8d515b4c`). So the two type hooks also set R7 = -1 while insert's page shows: the compare always fails, no new patch. **An LFO aimed at the effect:** type `value`, `lfo_params` `[1000, -12000, 9216, 2000]`: white (the third word, 1024..11264 in steps of 1024) picks the target, 9216 the effect (2000 to 7168 did not; ochre's sign does not matter). Every synth sound delay, without fx train, track 1 delay at 125 ms / 16: the old pack's track page showed the sound's moving values (500, 125, 62.5 ms, speed 22 in three shots 0.4 s apart), the new pack's stayed at 125 ms / 16; the synth's own delay page still moves with its LFO in both. The T1-T4 run is unchanged with it (both disks, no hazards).
   **On the unit (2026-12-04, about 13:14, spike SHA-256 `beef5310…`, kept on the unit at the owner's word):** red's click opened track 1's delay page (screen 10); T2 to track 2's cwo (15), T1 back (10), T3 to insert's page (27 then 77, low-pass has no stock page), again red, T2, T3, then red on T2 (15) and T1 (10). Track 2 stepped through every stock type to cwo, each built. No fault, no restart. The owner: with synth sound 3 a value LFO on its delay, track 1's delay page **stayed still** (the leak fixed). Not in this run: a knob turn on a stock page with this build (shown with spike 7, 618 moves), the way out of a page (help, a mode change).
3. **The page's meters: first part done (`stock-spike` 21e30ea; emulator).** Read-logging run (`--watch` on the sound's delay object `0x11906918`, 1 KB, with its page up): only the delay's process (`0x8d506266`..`0x8d5065ba`) and a pack read the object; the page never does. The delay keeps a level in a **meter table**, 16 entries of 8 bytes at `0x119047d4`, entry `[obj + 0x18]` (set by init's index): `W[0x119047d4 + 8 x idx]` = max(old, peak), then x 0x7f00 (`0x8d506562`..`0x8d50658e`). The page reads its entry at `0x8d515552` (`P2 = 0x119047d4`, `P3 = P2 + P5`, P5 0 synth / 16 drum when a mode word is 3; four half-words, then `P2 + 8 + P5` at `0x8d515600`). Every type's process uses the table (code sites: cwo `0x8d503572`, delay `0x8d50654c`, nitro `0x8d508386`..`0x8d508438`, grid `0x8d5088a2` `0x8d509066`, punch/terminal `0x8d50ee32` `0x8d50fdba`, phone `0x8d5109b0` `0x8d511892`; another writer `0x8d518438`), each with its index in its own field (`+0x18`, `+0x28`, `+0x188`, `+0x1a4`...). Our instances were built with index 0, so **a track's effect wrote the synth's entry**: the synth's own delay page showed the tape's level. Fix, every type alike: each track keeps its own copy of the table's 32 words, swapped in around its process on the audio thread (the sound's words out, the track's in, then back); a fifth hook at `0x8d515552` (8 bytes, sum `0x67548250`) adds `op1f_insert_fxmeter` (the track's copy less the table) to P5 while insert's page shows. Shots, noise on the tapes, tape playing, track 1 delay, the synth's delay silent: old pack, the ring round the centre (the level) on the synth's own page; new pack, not there, and on track 1's page. The T1-T4 run unchanged, no hazards in insert (check with each run's placement: without fx train insert sits at `0x85194e34`, with it `0x851ccc14`). Left: the INPUT bar is the same in old and new and in both shots of a page (it differs only between speed 16 and 22): it looks drawn from the words, not a live level; the reels did not move in these shots. A page's read of the table by the display thread during our swap can see the track's words for one frame (rare, on the sound's page only); not seen. The other six types (emulator, same set-up: noise on the tapes, track 1 the type, every synth sound the same type and silent; old pack against new, track page and the synth's own page): **terminal**: the old synth page showed the green text lines (the tape's level), the new one's screen is empty, both track pages show the text; **cwo**: the new track page draws the cow in its active colour, the old one grey (the synth's silent cwo overwrote the shared entry); grid, punch, phone, nitro: no difference to see at those moments and nothing broken (their pages animate by themselves, so pixel counts do not decide). To do: the unit.
4. Each step: emulator first (the six-type script `page/run11.sh` and `in11.txt`, fx train installed and not, `--hazards`), then build, commit on the branch, record here, and ask the owner to be at the unit for one install of the spike (door: `tools/unit_put.mjs`, then he presses T1; logs: `tools/unit_logs.mjs`). Put version 6 back (`main` build) when the test is done, unless he wants to keep the spike.
5. Known and acceptable for the spike: spring and mother left out (fx train owns the code patches their regions need; ask Faust before touching them); a stock effect's cost up to 83,100 cycles a block (punch).

### B. The agreed design (after the spike; on `main`, a new version)

What the owner decided (see "The new direction" and the design rule above):

- **Two effects a track, in a chain**, tracks 1 to 4 (eight places in all: the base's `OP1F_RACK_PLACES`). Effects: the unit's own (the spike's seven; spring and mother if Faust agrees), every pack effect (the base's rack: `op1f_rack_list`, `op1f_rack_ready`, `op1f_rack_run`), and insert's own (low-pass, level; later the TimeShaper-like one), which show only in insert's list.
- **Insert's chain page** holds only the chain and may use all 24 knob gestures (turn, shift + turn, press + turn, shift + press + turn, press/click, shift + press); a turn while a knob is held reaches the pack between its down (61 to 64) and up. **The effect's own page opens from it**, and there insert takes nothing but a short help press back (so an effect keeps all its controls). Stock effects: the spike's page. Pack effects: their own page needs a base change (base 44's `op1f_rack_page` only works on T3 of a sound riding the host's layer): left for later by the owner; meanwhile a pack effect has no page of its own from insert (or a plain page drawn by insert from its table: ask first).
- **Picking from a list, like Shift+T3** (every effect by name, insert-only ones marked, those over the budget greyed).
- **A cost budget** that counts declared cycles (pack effects declare up to 84,000; stock measured: delay 22,400, terminal 36,300, phone 47,400, grid 53,000, nitro 40,800, cwo 44,500, punch 83,100) and refuses an effect past it, beside the valve.
- **Kept with the tape by name** (`insert_fx` version 2: effect names, not insert's numbers, since pack ids change; read version 1 too).
- The tape screen's mark (version 6) stays: a track's box lit when either slot is on.
- **First step: a mockup of insert's chain page** (the mockup of 2026-12-04 gave the four knobs to the effect's values and is superseded): the two slots of the selected track, the list, where amount and bypass go, which gesture opens the effect's page, using the 24 gestures. Show it to the owner and agree it before building (his rule: a mockup before changing what the unit's screen shows).
- Then build in steps he can test on the unit: (1) the chain with stock and insert's own effects and the list, (2) pack effects through the rack, (3) the budget, (4) keeping by name. Emulator before each unit install.

### Other, unchanged

- **Tracks 5-8 (waiting on Faust).** Why tracks 5-8 need a change in `8 tracks` (read in Faust's source of 2026-11-30, `build_b_play.cpp`; the unit runs 8 tracks v14, not checked against it): insert works on a track's own dry output, `sum += wet - dry` (or the exact rebuild near full scale), and stock gives that for tracks 1-4 (`0x8f01e3ec(t)`). 8 tracks resamples 5-8 in `op1f_mixer_ext` (its call at `0x11a0829a`) and adds them, after their gains, into a per-sample `sum_left`/`sum_right` and then into the stereo sums, before the stock mixer, where insert's hook sits; it keeps no per-track output ("Tracks 5-8 have no per-track output"). So at insert's hook tracks 5-8 exist only inside the sums, and redoing 8 tracks' resampling in insert would duplicate it and still need its result taken out. Asked of Faust (2026-12-04), smallest first: (1) the four extension tracks' `out_left`/`out_right` (after the strip's gains, before the tape level and the sum) kept in four exported 64-sample stereo buffers in stock's layout, with a block counter or written flag, so insert treats 5-8 as 1-4 from its own hook; or (2) a weak hook per extension track's block before the add (needs his per-sample loop turned per track). Insert's side: SELECTED_TRACK 4-7, slots and keeping for 8 tracks.

- Later: the TimeShaper-like effect, only in insert's list; the cheaper filter (shelved: the planned 14-slot hand loop).
- Never tried: the tracks' own outputs staying dry (USB); live playing through a track; tails stopping with the tape.
- Housekeeping: `probe/probe.cpp` is stage 1's and stale; `build.py` uses `~/open-field` as it stands (pin a commit); a licence, Faust's credit for the stock-effect code (fx train, MIT) and no personal details before going public; ZooQ v15 into the repo once its phase 8 is done.
- Before chasing a knob or a page that "does not work", look at the sound's LFO (T4): synth sound 3's LFO aimed at its effect looked like a dead ochre knob on 2026-12-04.

## Rules agreed with the owner

- Never put firmware bytes, listings, unit logs or stock pictures into a repository. Logs and listings stay in the session scratchpad.
- Say what was tried where: emulator, Mac or unit. A build or emulator run is not proof the unit works.
- Commit and push to `booboono1/open-field-packs` (private) is fine; never push to LaP0573's repos; no PRs or catalog listings unless asked.
- The unit: he allowed pack swaps through the door (he presses T1 to confirm) and the selected tape for tests. Ask before anything else that changes the unit.
- **Log file names are not in time order.** Never take the first name as the newest; use `tools/unit_logs.mjs`, which takes what is new or growing, and check uptimes inside.
- Use `python3.12 -I` for open-field's tools.

## Tools (`insert/tools/`)

| File | Does |
|---|---|
| `midi_read.c`, `midi_state.c`, `midi_put.c` | CoreMIDI bridges to the OP-1 (`clang -O1 -o midi_read midi_read.c -framework CoreMIDI -framework CoreFoundation`). read: only hello/status/logs/logread pass; state: hello/status/list/hash; put: door commands but remove |
| `unit_logs.mjs DOOR DIR` | every log that is new or grown since the last run (`seen.json` in the working folder); names the one growing now. `DOOR` is open-field's `builder/door.mjs` |
| `unit_state.mjs DOOR` | the unit's hello and the hashes of some packs |
| `unit_put.mjs DOOR FILE SHA256` | sends one pack file only if its SHA-256 matches; the unit asks for T1, then restarts |
| `soak_build.py W` | builds the harness (`probe/soak.*`, never for a unit) |
| `emu_tape_noise.py DISK` | puts noise on every tape of an emulator disk copy (maps rewritten) |
| `emu_put_slots.py DISK JSON` | writes `insert_fx` into every tape of a disk copy |
| `emu_monkey.py SEED SECONDS` | a random input script, help presses included |
| `emu_shots_png.py OUT.png SHOTS...` | emulator screen shots into one PNG |
| `fx_test.cpp`, `fx_lock_test.cpp` | Mac tests of the low-pass (`clang++ -std=c++14 -O2 -I insert ...`) |

Emulator runs: copy `~/open-field/emulator/disk` with `cp -Rc`, add the packs (base 54 and Faust's current packs match the unit), run `op1emu --syms syms.txt --disk COPY --out OUT --seconds S --input SCRIPT [--audio-raw a.raw] [--timing unit] [--hazards] FIRMWARE`. The disk's selected tape is tape 3.
