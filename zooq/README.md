# ZooQ

A four-band parametric EQ for the OP-1 Field, as an [open-field](https://github.com/LaP0573/open-field) pack for OS 1.7.3. It shows as `zooq` in the unit's lists of effects, on a synth sound, a drum sound or the master. (It was called `eq` up to version 11.)

- **Four bands**, one on each knob:
  - **blue:** low shelf, high-pass 6 to 36 dB/oct, or notch, from 30 to 494 Hz
  - **ochre and grey:** bell, notch, band-pass, or a low shelf (ochre) or high shelf (grey), from 80 Hz to 12.2 kHz
  - **red:** high shelf, low-pass 6 to 36 dB/oct, or notch, from 2 to 15.8 kHz
- **The page (T3):** each band has a corner with its type and its frequency as heard. Each band also has an animal of its own that moves with what the band does to the sound.
- **Gestures:**
  - **turn:** the frequency. It speeds up the faster you turn: 1/96 of an octave a detent when slow, up to a third of an octave when fast.
  - **shift and turn:** the gain, -12 to +12 dB, on a bell or a shelf.
  - **press and turn:** the Q.
  - **click:** the next band type.
  - **hold for half a second:** the band off or on.
  - **shift and click:** the band back to its first settings.
- **Kept settings:** each band's type, gain, Q and on/off are kept with the sound, or with the master.

## Build

It is built with the tools and headers of an open-field checkout. `CLAUDE.md` has the exact commands: the card, the pack, and the two Mac test programs (`tests.cpp` for the filters, `tests_page.cpp` for the page and the gestures). Generated files (`eq_tables.h`, `eq_glyphs.h`, `eq_animals.h`, `zooq_card.s`) come from their `gen_*.py` scripts or from `pack_build.py card`. Don't edit them by hand.

`CONTEXT.md` is the engineering log: the decisions, every run on the unit and its figures.

Nothing of the OP-1 Field's firmware is in this repository.
