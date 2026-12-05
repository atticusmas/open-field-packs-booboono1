# Requests for Faust, from `insert`

**Answered 2026-12-05: all three built** (base 57 `op1f_rack_page_show`, merged on open-field `main`; fx train 28 exports the two words; 8 tracks 18 `op1f_ext_share`). See `CONTEXT.md`, "Faust's answer". Kept below as sent.

Checked on 2026-12-04 against the newest of each: the base at open-field `main` (base 55, commit `236ad76`), and fx train 27 and 8 tracks 14 at open-field-packs `main` (commit `0851815`). None of them has these yet.

`insert` puts a chain of two effects on each of the OP-1 Field's tape tracks 1 to 4: the unit's own effects (built as fx train builds its wagons), other packs' effects (through the base's rack), and a few of its own. All of it runs on the unit today, and three things would make it better. Each one is small and only adds; nothing that exists changes.

## 1. Base: show a hosted effect's own page anywhere

**Today.** insert hosts other packs' effects with `op1f_rack_ready` and `op1f_rack_run` at its own places (`which` 0 to 7), called from its own audio hook in the tape mixer. That works well on the unit: picks, sound, values, cost.

The page is the problem. `op1f_rack_page` shows an effect's own page only on T3 of a sound or the master, and only while that place rides the host's layer. That suits fx train's `train`. insert's slots live in tape mode, though, and no place on the screen there rides a layer of insert's, so the base answers `OP1F_NOT_HERE`. Owners only get the four rack values on a page insert draws: no shift controls, no settings of the effect's own, and not the effect's picture.

**What would be enough.** A host's call such as

```c
// From the host's frame function, once a frame while the host wants the page.
int op1f_rack_page_show(const Op1fCard* card, unsigned which, int* words);
```

With it, the base would:

- **Show the page:** the page of the instance at `which` (its page that stands in, or the base's blank page with its name), in whatever mode the unit is in, over the host's own page.
- **Route the controls:** the knobs' turns, clicks and presses, shift included, go to that effect's pack as they do on T3.
- **Report changes:** hand back, through `words`, what the page changed, as `op1f_rack_page` does now.
- **End it:** on a frame without the call. (insert brings its own page back on the help key.)

For effects that declare wagons, the instance's place and kept settings would work as they do on a wagon: insert would keep the kept text with its slot through `op1f_rack_place` and `op1f_rack_kept`. For older effects, the fallback with their four values is fine.

## 2. fx train: export `op1f_spring_base` and `op1f_mother_base`

insert also runs the unit's spring and mother on tape tracks. Their state's address comes from an immediate in their process, so fx train's three stubs (`build_h_regions.s`, at `0x8d517dfe`, `0x8d51849a` and `0x11a066ee`) read your two words instead. insert does what fx train does for a wagon: it sets the word to the slot's own region around its process call, on the audio thread, and puts it back after.

The words aren't in fx train's `exports`, so insert finds them through fx train's patch: the absolute call at `0x8d517dfe` to the spring stub, then each stub's `P4.H` and `P4.L`. That works on the unit, but it depends on your code's layout.

**Ask:** add the two names to `exports`, and keep them meaning what they mean now. insert asks for them weakly, so without fx train it simply leaves spring and mother out.

## 3. 8 tracks: a per-track output for tracks 5 to 8

insert works on a track's own dry output: `sum += wet - dry`, or the exact rebuild near full scale. Stock gives that output for tracks 1 to 4 (`0x8f01e3ec(t)`).

8 tracks resamples tracks 5 to 8 in `op1f_mixer_ext` and adds them, after their gains, straight into the stereo sums. That happens before the stock mixer, where insert's hook sits, and no per-track output is kept ("Tracks 5-8 have no per-track output"). At insert's hook, tracks 5 to 8 exist only inside the sums.

8 tracks 14's new exports (`op1f_ext_api`, `op1f_ext_map`, `op1f_ext_put`, `op1f_ext_quiet`) are about the tape storage of tracks 5 to 8, not their sound. 8 tracks already calls weak hooks for sidechain's duck (`op1f_duck_block_gains`, `op1f_duck_gain`), so a weak hook of this kind has a precedent.

**Ask, smallest first:**

1. **Four exported buffers:** keep each extension track's `out_left` and `out_right` (after its gains, before the tape level and the sum) in four exported 64-sample stereo buffers, in stock's layout. Add a block counter or a written flag. insert would then treat tracks 5 to 8 like 1 to 4, from its own hook.
2. **Or a weak hook:** call a weak hook with each extension track's block before it's added. That needs the per-sample loop turned into a per-track one.

---

Happy to test any of these on the unit and in the emulator, and to send logs.
