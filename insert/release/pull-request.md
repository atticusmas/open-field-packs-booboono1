# insert: two effect slots on each tape track

The pull request to open-field that adds `catalog/packs/insert.json` (a copy is beside this file). Not opened yet: the owner waits for Faust's answer to `../requests-for-faust.md` first. Before opening it, set `commit` in `insert.json` to the commit that holds the pack to list, and its `sha256` and `bytes` (and the picture's) if they changed; then run `python3.12 -I tools/catalog_check.py --files <folder with insert.pack>` in open-field.

---

insert puts a chain of two effects on each of tape tracks 1 to 4: the unit's own effects (built and run as fx train builds its wagons, MIT, credited), and a low-pass and a level of its own. Other packs' effects through the rack are built and were tested on the unit, but are off in this version (`INSERT_PACKS` 0, so it needs level 7 and names no rack helper) until a hosted effect's own page can be shown on a tape track (see the requests). The chain page opens with a help tap in tape mode, and each slot's effect page opens from it. Source: https://github.com/booboono1/open-field-packs/tree/main/insert (manual, README, notes).

**Firmware changes (6 places):**

- one jump at the tape mixer's entry, `0x8f01f4e0`, beside 8 tracks' call
- five 8-byte hooks in the effect page's update, so a slot's own page shows its own words, type and meters in tape mode

**Spring and mother** use fx train's region words. fx train doesn't export them, so insert finds them read-only through its patch, checking every instruction, and leaves them out otherwise. Asking to export them, along with two other asks, is in `insert/requests-for-faust.md`.

**Budget:** insert keeps itself under 145,000 cycles a block, refusing picks past it. Grid, spring and mother are warmed on silence before they're heard.

**Tested** on an OP-1 Field (1.7.3, base 54, with fx train, 8 tracks and other packs):

- the chain page and its 24 knob gestures
- the ten unit effects and their pages, with T1 to T4
- pack effects (version 10, with `INSERT_PACKS` 1): pong, syrup, chroma, lint, footage
- keeping across tape switches, including a pack effect whose number had moved
- steady play at about 31% of a block with no late audio blocks

The budget's refusals were tested in open-field's emulator, which found no hazards in insert. `catalog_check.py --files` passes.
