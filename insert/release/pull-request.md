# insert: two effect slots on each tape track

The pull request to open-field that adds `catalog/packs/insert.json` (a copy is beside this file). Before opening it, set `commit` in `insert.json` to the commit that holds the pack to list, and its `sha256` and `bytes` (and the picture's) if they changed; then run `python3.12 -I tools/catalog_check.py --files <folder with insert.pack>` in open-field.

---

insert puts a chain of two effects on each tape track (1 to 4, and 5 to 8 with 8 tracks 18 or later): the unit's own effects (built and run as fx train builds its wagons, MIT, credited), other packs' effects through the rack, and a low-pass and a level of its own. The chain page opens with a help tap in tape mode, and each slot's effect page opens from it. With base 58, an effect that declares wagons shows its own page there through `op1f_rack_page_show` (named weak: on an older base insert shows the effect's four values); its settings beyond the four values (`OP1F_KEEP_HOSTED`) are kept with the tape. Source: https://github.com/booboono1/open-field-packs/tree/main/insert (manual, README, notes).

This brings the entry from version 11 to 15. Besides the above: the FX OFF page shown when the current sound's own effect was off, a unit effect's words from a damaged tape held to range (version 11 could stop the unit at play), the synth and drum keys working over insert's pages, a list that stays open, an overload valve that fades the costliest slot instead of all, and with 8 tracks a list clear of the track numbers.

**Firmware changes (8 places):**

- one jump at the tape mixer's entry, `0x8f01f4e0`, beside 8 tracks' call
- five 8-byte hooks in the effect page's update, so a slot's own page shows its own words, type and meters in tape mode
- two at the first load of the synth's and drum's "effect on" getters (`0x8d5042a8`, `0x8d504278`), answering on while insert shows a track's page

**Spring and mother** use fx train 28's `op1f_spring_base` and `op1f_mother_base` (named weak); with an older fx train insert finds them read-only through its patch, checking every instruction; without fx train it leaves them out.

**Budget:** insert keeps itself under 145,000 cycles a block, refusing picks past it. Other packs' effects count their declared cycles. A valve fades the costliest playing slot when insert's blocks fall more than 3 blocks behind; a knob brings it back.

**Tested** on an OP-1 Field (1.7.3) with 8 tracks 18, fx train 28 and about 60 other packs:

- base 58 (release 0.39), the main build before it with the same `op1f_rack_page_show`, and the released base 56: other packs' own pages (flamingo, smash, footage, laundromat, orbit) and, on base 56, insert's four-value page in their place
- the ten unit effects and their pages, T1 to T4 and tape + T1 to T4, the mode keys, kept settings across tape switches and restarts
- heavy sessions up to 93 % audio load: insert at most about 150,000 cycles, no exception, the valve never acting where insert was not behind

In open-field's emulator: timed soaks of random use with `--hazards` (none in insert), every valve action inside a stretch the firmware itself reported late. `catalog_check.py --files` passes on open-field main.
