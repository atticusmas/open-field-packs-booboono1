# open-field packs

Packs for the OP-1 Field, for [open-field](https://github.com/LaP0573/open-field) on OS 1.7.3.

- **insert:** two effect slots on each tape track, with the unit's own effects.
- **zooq:** a four-band EQ in the unit's lists of effects, with animals that move with the sound.

Unofficial: not affiliated with Teenage Engineering. Nothing of the firmware is in this repository.

| Pack | What it is | Where it shows | Version | File |
| --- | --- | --- | --- | --- |
| [insert](#insert) | Two effect slots on each tape track: the unit's own effects, other packs' effects, a low-pass and a level | tape mode, a tap of help | 16 | [`insert.pack`](insert.pack) |
| [zooq](#zooq) | A four-band parametric EQ, one band on each knob | the effect lists of a synth, a drum or the master | 14 | [`zooq.pack`](zooq.pack) |

## insert

[![insert's chain page: track 1, the unit's grid into insert's low-pass](pictures/insert.png)](pictures/insert.png)

A chain of two effects on each of tape tracks 1 to 4, like an insert chain in a mixer. The sound of the track goes through slot A, then slot B. A slot holds one of the unit's own effects (delay, grid, punch, phone, nitro, cwo, terminal, spring, mother, fazer), another pack's effect (with its own page from base 58), or insert's own low-pass or level. With 8 tracks, tracks 5 to 8 too. In tape mode, tap **help** for the chain page of the selected track. **T1** to **T4** pick the track. The pages are in the unit's own look: its font, its effect list and its effect pages' corners, put together on the unit from its own pictures.

|  | Blue | Ochre | Grey | Red |
| --- | --- | --- | --- | --- |
| Turn | slot A's amount | slot B's amount | | the chain's amount |
| Shift + turn | A's amount, fine | B's amount, fine | | the chain's, fine |
| Press and turn | open the list for A (turn, then click blue to pick) | open the list for B (turn, then click ochre to pick) | | |
| Click | A's effect page | B's effect page | swap A and B | the chain off or on |
| Shift + click | bypass A | bypass B | | amounts back to full |

[![The list on slot A, in the unit's own list look: the unit's effects, then other packs'; those over the budget greyed](pictures/insert-list.png)](pictures/insert-list.png)

- **An effect page:** the unit's own effects show their own page, as on a sound. Their four knobs set the track's slot, not your sounds. Other packs' effects with a page of their own show it (base 58 or later); the rest show their four values. Low-pass and level get a page of their own (below). A tap of help goes back to the chain.
- **The budget:** insert keeps all its slots under about a quarter of the processor. The chain page shows the cost. An effect that would go past it is greyed out in the list.
- **Kept with the tape:** every slot, value and setting, including other packs' effects' settings beyond their four knobs.
- **Needs:** spring and mother need fx train on the unit. Fazer is offered while your unit has it unlocked. Tracks 5 to 8 need 8 tracks 18 or later (hold tape and press T1 to T4).

[![Insert's page for low-pass](pictures/insert-lowpass.png)](pictures/insert-lowpass.png)

More: the [manual](insert/manual.md), the [notes for developers](insert/README.md), [what's new](insert/changes.json).

## zooq

[![zooq's page while the sound plays](pictures/zooq.png)](pictures/zooq.png)

A four-band parametric EQ. It shows as `zooq` in the unit's lists of effects, on a synth sound, a drum sound or the master. Its page (T3) has a corner for each band, with its type and frequency, and an animal for each band that moves with what the band does to the sound.

|  | Blue | Ochre | Grey | Red |
| --- | --- | --- | --- | --- |
| Band | low shelf, high-pass 6 to 36 dB/oct, or notch; 30 to 494 Hz | bell, notch, band-pass or low shelf; 80 Hz to 12.2 kHz | bell, notch, band-pass or high shelf; 80 Hz to 12.2 kHz | high shelf, low-pass 6 to 36 dB/oct, or notch; 2 to 15.8 kHz |
| Turn | the frequency (faster turns go further) | the same | the same | the same |
| Shift + turn | the gain, -12 to +12 dB | the same | the same | the same |
| Press and turn | the Q | the same | the same | the same |
| Click | the next band type | the same | the same | the same |
| Hold half a second | the band off or on | the same | the same | the same |
| Shift + click | the band back to its first settings | the same | the same | the same |

[![zooq's page with the low shelf's gain shown](pictures/zooq-gain.png)](pictures/zooq-gain.png)

Each band's type, gain, Q and on/off are kept with the sound, or with the master. Still being tested on the author's unit. More: [zooq's notes](zooq/README.md).

## Pictures

The pictures are each pack's own page at twice its size. Insert's come from open-field's emulator; zooq's from its page tests (`zooq/tests_page.cpp --preview`). The unit's own effect pages are not shown: they are the firmware's.

## Install

On the [open-field install page](https://lap0573.github.io/open-field/), connect the unit, press **+** in the packs section and pick the `.pack` file. Send the change, then press **T1** on the unit to confirm.

On Windows or Linux you can also copy the `.pack` file into the unit's `packs` folder in disk mode, then leave disk mode and restart.

If a pack ever acts up, hold **help** while switching on: the unit starts without packs, and you can take the pack away.

## Build

Each pack's folder holds its source and its `recipe.json`. The finished packs are at the top. Build with an open-field checkout:

    python3.12 -I build.py --open-field ~/open-field --make insert
    python3.12 -I build.py --open-field ~/open-field zooq

`--make` writes the tables and cards again from `profile.json` and `recipe.json`.

## About

Packs for the OP-1 Field, for open-field on OS 1.7.3. Unofficial: not affiliated with Teenage Engineering. MIT licence ([LICENSE](LICENSE)). insert builds the unit's own effects as Faust's fx train does (MIT), with thanks.
