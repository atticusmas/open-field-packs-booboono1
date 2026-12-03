# ZooQ (zooq, formerly eq): instructions for assistants

The pack was named `eq` up to version 11; from version 12 its pack, effect and card are `zooq` (the main source is `zooq.cpp`, the pack `out/zooq.pack`). The kept member stays `eq_bands`, and the inner headers keep their `eq_` names.

Read `CONTEXT.md` first (the engineering log), then `.planning/STATE.md`.

This is an open-field pack. It is built with the tools and headers of the open-field checkout at `~/open-field`. That repository's `AGENTS.md` applies here in full. The short form:

- **Never** put anything of the firmware into this repository: no firmware bytes, listings, unit logs or device pictures. Keep compiled listings and unzipped logs in the session scratchpad.
- Everything is for OS 1.7.3 (`1.7.3+0`).
- **Say what was tried.** Report what was built, what ran on the unit and what did not. A Mac test or a build is never proof that the unit works.
- **Never change the unit.** the owner copies every pack and sends log zips from `~/Downloads`. Ask before any step that touches the unit.
- Never push or publish, and never open a pull request (including a catalog listing), unless asked.
- Never edit generated files: `eq_tables.h` comes from `gen_tables.py`, `eq_glyphs.h` comes from `gen_glyphs.py`, `eq_animals.h` comes from `gen_animals.py`, and `zooq_card.s` comes from `pack_build.py card`.
- Audio thread: no float, no 64-bit multiply, no division by a variable, 1 KiB of stack, no logging, no waiting. Frame function: return quickly, and never write a file while disk mode is open.
- Use `python3.12 -I` for open-field's tools, run from `~/open-field`.

## Build and check

From `~/open-field` (the pack tool refuses to overwrite):

```bash
rm -f ~/open-field-projects/zooq/zooq_card.s && python3.12 -I tools/pack_build.py card --recipe ~/open-field-projects/zooq/recipe.json --out ~/open-field-projects/zooq/zooq_card.s
```

```bash
rm -f ~/open-field-projects/zooq/out/zooq.pack && python3.12 -I tools/pack_build.py build3 --recipe ~/open-field-projects/zooq/recipe.json --profile profiles/op1f-1.7.3.json --out ~/open-field-projects/zooq/out/zooq.pack
```

```bash
clang++ -std=c++14 -O2 -Wall -o /tmp/eq_tests ~/open-field-projects/zooq/tests.cpp && /tmp/eq_tests
```

```bash
clang++ -std=c++14 -O2 -Wall -o /tmp/eq_page_tests ~/open-field-projects/zooq/tests_page.cpp && /tmp/eq_page_tests
```

`tests_page.cpp` also takes `--preview DIR`, which writes `rest.ppm` and `rest@2x.ppm` there: DIR is in the session scratchpad directory, never in a repository.

```bash
python3.12 -I ~/open-field-projects/zooq/gen_glyphs.py
```

That writes `eq_glyphs.h`. `NUMERAL_STROKE` in `gen_glyphs.py` sets the numerals' weight: change that one line and run it again.

```bash
python3.12 -I ~/open-field-projects/zooq/gen_animals.py
```

That writes `eq_animals.h`. `ANIMAL_STROKE` in `gen_animals.py` sets the animals' line weight and `WHALE_LIFT` the whale's height above the line: change one line and run it again. Its last line gives the cover bytes and the projection for all 14 animals (`COVER_BITS = 4` halves them if they pass the limit). `tests_page.cpp --preview DIR` also writes one sheet a drawn animal (`animal-NAME.ppm`) into the scratchpad.

```bash
python3.12 -I tools/publish_check.py --forms-only ~/open-field-projects/zooq
```

Give a behaviour change a new `version` in `recipe.json`, and record each unit run in `CONTEXT.md`.
