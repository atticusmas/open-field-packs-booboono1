# open-field packs

Packs for the OP-1 Field, for [open-field](https://github.com/LaP0573/open-field) on OS 1.7.3. Unofficial: not affiliated with Teenage Engineering. Nothing of the firmware is in this repository. MIT licence ([LICENSE](LICENSE)).

| Pack | What it does | Version | State | File |
| --- | --- | --- | --- | --- |
| [zooq](zooq/README.md) | A four-band EQ, one band on each knob, with animals | 14 | not stable: on my unit, possible underruns not settled | [`zooq.pack`](zooq.pack) |
| [insert](insert/README.md) | Two effect slots on each tape track 1-4: the unit's own effects, other packs' effects, a low-pass and a level ([manual](insert/manual.md)) | 10 | tested on my unit | [`insert.pack`](insert.pack) |

## Install

Copy a `.pack` file into the unit's `packs` folder in disk mode, leave disk mode and restart. If one acts up, hold Help while switching on: the unit starts without packs.

## Layout

A folder per pack holds its source and `recipe.json`. Finished packs are at the top. Branch `main` is work in progress. Nothing is stable yet; a `stable` branch comes with the first pack that is.

## Build

    python3.12 -I build.py --open-field ~/open-field zooq

`--keep` also writes the pack at the top, for a pack tried on a unit. `--make` rewrites tables and cards. The build commands inside `zooq/` and its notes are from its old repository: use `build.py`.
