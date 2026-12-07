# insert

A chain of two effect slots on each of the OP-1 Field's tape tracks 1 to 4 (and 5 to 8 with Faust's 8 tracks 18), as an [open-field](https://github.com/LaP0573/open-field) pack for OS 1.7.3. A slot holds one of the unit's own effects, another pack's effect, or one of insert's own (low-pass, level). Version 16.

How to use it, for owners: [manual.md](manual.md). What changed: [changes.json](changes.json).

## Needs

- open-field with a base of level 8 or later. Tested on base 58 (release 0.39) and base 56, firmware 1.7.3. Other packs' effects show their own pages from base 58 (`op1f_rack_page_show`; insert names it weak, so an older base shows insert's four-value page).
- For spring and mother: fx train on the unit (see below).
- Nothing else. 8 tracks, fx train and other packs may be installed beside it.

## How it works

**The hook.** One jump at the entry of the tape mixer, `0x8f01f4e0`, which the tape driver calls once per 64-sample block. 8 tracks patches the driver's call at `0x11a0829a` and calls the same function, so both run. At that point:

- Stock has written each track's own output (`0x8f01e3ec(t)`: 64 left words, then 64 right, after the track's level and pan).
- The stereo sums are at `0x119027a0` and `0x119028a0`.

A track's chain works on a copy of its output:

1. Slot A, mixed by its amount.
2. Slot B on that, mixed by its own amount.
3. The chain's amount, against the dry output.

The difference goes into the sums (`sum += wet - dry`). Near full scale, the sums are made again exactly. The tracks' own outputs are only read.

**The unit's own effects** are built and run as fx train builds its wagons:

- The type's constructor into insert's own memory, its init, then its `process` on the audio thread.
- State a type keeps outside its object is pointed at the slot's own region around each call, and put back after: delay's and cwo's table entry, nitro's three words, spring's and mother's region words, and the effects' meter table.
- Grid, spring and mother do about twice their work in their first 16 blocks after they are built. So they run those blocks on silence before they are heard, while the tape stands.

**Their pages are the unit's own,** shown in tape mode:

- Insert's function goes in the tape controller's screen word.
- Five 8-byte hooks in the page's update (`insert.s`, `profile.json`) point its reads of a sound's words, type and meters at the slot's own.
- A knob turn moves the slot's words, by the effect's own knob rows.
- An effect page asks whether its effect is on, to draw the unit's FX OFF over it. Which question it asks follows the last instrument mode: the synth's (`0x8d5042a8`), the drum's (`0x8d504278`), or the master's (`0x8d50424c`) after the mixer. Three 8-byte hooks, one in each question, answer "on" while insert shows a track's page. The master's hook (`0x8d504250`, inside its question) answers so only for the page's two asks (from `0x8d516878` and `0x8fc563b8`): the mixer's own asks of the master's question are left alone.

**Spring and mother** compute their state's address from an immediate. fx train replaces those three loads with stubs that read two words of its own, and insert sets those words around its own call, as fx train does for a wagon.

- fx train does not export the words, so insert finds them through fx train's patch: the absolute call at `0x8d517dfe` to the spring stub, then each stub's `P4.H`/`P4.L`, checked instruction by instruction.
- If anything does not match, or fx train is not there, spring and mother are not offered.
- It reads only. A request to export the words is in [requests-for-faust.md](requests-for-faust.md).

**Other packs' effects** (`INSERT_PACKS` 1) run through the base's rack (level 8):

- `op1f_rack_ready` at insert's places 0 to 7 (a slot's place), from the frame function each frame.
- `op1f_rack_run` with their values (`OP1F_RACK_VALUES`), from the audio hook.

An effect that declares wagons shows its own page from its slot: while that page is wanted, the frame function calls `op1f_rack_page_show(card, rack place, words)` every frame (base 58), and stops calling on help, a mode key or a track change. Its settings beyond the four values (`OP1F_KEEP_HOSTED`, at most 44 bytes) are read with `op1f_rack_kept` and handed back with `op1f_rack_place` before `op1f_rack_ready`; insert keeps them with the tape under `insert_kept`. Other effects, and every effect on a base without `op1f_rack_page_show`, show insert's page of the four values.

**The budget.** Insert keeps its slots under 145,000 cycles a block, a quarter of a block. A slot costs:

- a unit effect: its measured most
- another pack's effect: its declared `cycles`
- low-pass and level: their own
- every slot: plus 5,000 for insert's copy and mix

Every slot with an effect counts, bypassed or not. A pick past the budget is refused. A tape whose chains cost more plays what fits, in place order. The valve stays as before: blocks late by more than 46 ms in all fade the chains out until a knob is turned.

**Kept with the tape:** `insert_fx`, version 3. That is 225 numbers: each of the eight tracks' chain amount and on, then each of the 16 slots' type, values, amount, bypass and eight words. A unit's effect's words are held to what its page can set when a tape is read (words 0 to 3 through the unit's own knob function with no turn, 4 to 7 its first values).

- A pack effect's words hold its values and a 16-bit sum of its name. It is found by its number while the name matches, else by name.
- Version 2 (the same for four tracks) is read into tracks 1 to 4, version 1 (one slot per track) into their slot A.

## The page's look

Insert's pages are drawn in the unit's own look: its font, its effect list and the corners of its effect pages. One picture of insert's is put together on the unit from the unit's own `delay.svg` (open-field's picture instructions, of the second kind): the chain, the list and a slot's page are groups in it, shown or hidden by the code, and every word is set in the unit's own letters on a place of insert's. Nothing of the unit's pictures is in the pack or in this repository. If the picture cannot be made, the pages are painted as in version 15.

`insert/insert.svg.make` and `insert/insert_face.h` are made by `insert/tools/insert_face.py`, from a copy of the unit's own `content/display` (named in `UNIT_DISPLAY`) and an open-field checkout (in `OPEN_FIELD`). Its layout check, `insert/tools/test_insert_face.py`, asks for clear gaps between every word, bar and frame. `insert/tools/make_insert.sh` makes the picture, its directory and the pack in one go:

    UNIT_DISPLAY=~/op1-display sh insert/tools/make_insert.sh ~/open-field out

The made files are kept here, so `build.py` alone builds the pack, with no copy of the unit's pictures.

## Tracks 5 to 8

From 8 tracks 18 on, 8 tracks keeps each of tracks 5 to 8's share of the sums (`op1f_ext_share`, `op1f_ext_share_blocks`, `op1f_ext_share_at`; insert declares them weak). A share is after the track's strip and the tape level, like the firmware's outputs of tracks 1 to 4, so insert treats the eight tracks alike: `sum += wet - share`, or near full scale the exact rebuild in 8 tracks' own order (tracks 1 to 4 added one by one, saturating; then 8 tracks' sum of 5 to 8, from 0, track 5 first, added once). A share is this block's only when its block number equals 8 tracks' count; otherwise the track added nothing and its dry output is silence. Without 8 tracks, insert offers tracks 1 to 4 and keeps chains on 5 to 8 as they are.

The base gives a host 8 rack places, and eight tracks have 16 slots: a pack's effect (when `INSERT_PACKS` is on) takes a free rack place and keeps it while it holds one; with none free it shows NO PLACE. Delay, cwo, spring and mother share a pool of eight 512 KiB regions (4 MB, as before): the budget lets about five of them play at once.

## Adding an effect of insert's own

1. Write a header like `fx_level.h` with a `run`. What it may do is said in `fx.h`.
2. Add a line at the end of `EFFECTS` in `insert.cpp`, because a tape keeps an effect by its number.
3. Add it to `LIST` and to `cost_of`.

## Build

From the top of this repository:

    python3.12 -I build.py --open-field ~/open-field --make insert

The finished pack is at the top, `insert.pack`.

## Tested

On the author's OP-1 Field (firmware 1.7.3, base 54, with fx train, 8 tracks and other packs):

- the chain page, its 24 knob gestures, picking, bypass, swap and the chain
- the unit's ten effects and their own pages, with T1 to T4
- several packs' effects (pong, syrup, chroma, lint, footage), with their values
- keeping across tape switches, including a pack effect whose number had moved
- the warm-up, and steady play at about 31 % of a block with no late audio blocks

The budget's refusals were tested in the emulator; on the unit it was installed and read a tape.

Also in open-field's emulator (`op1emu`), with its hazard checks: none in insert.

## Credits

The unit's own effects are built, run and kept apart as Faust's fx train does it, in [open-field-packs](https://github.com/LaP0573/open-field-packs) (MIT): the constructor table, terminal's construction, the mother region's constructor, the state each type keeps outside its object, and the spring and mother region words. Thank you.

MIT licence: [LICENSE](../LICENSE).
