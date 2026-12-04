/* Made for OS 1.7.3. The pack `insert`, stage 1: entered by the jump the loader writes at 0x8f01f4e0, the entry of the
 * tape mixer, which the tape driver calls once for a 64-sample block, on the audio thread, with R0 (speed) and R1
 * (state). At that point the resampler has written each track's own output and the stereo sums of the tape. The stub
 * keeps the two arguments and RETS around one call and goes on into the firmware's function through the room.
 */
.text
.align 2
.global op1f_insert_entry
.type op1f_insert_entry, STT_FUNC
op1f_insert_entry:
    [--SP] = RETS;
    [--SP] = R0;
    [--SP] = R1;
    SP += -12;                          /* the argument space of the call */
    CALL op1f_insert_block;
    SP += 12;
    R1 = [SP++];
    R0 = [SP++];
    RETS = [SP++];
    P1.H = op1f_insert_room;
    P1.L = op1f_insert_room;
    JUMP (P1);                          /* the displaced instructions, then 0x8f01f4e8 */
.size op1f_insert_entry, .-op1f_insert_entry

/* The room: eight bytes the loader copies from the running firmware and the eight of the jump back. */
.section .bss
.balign 4
.global op1f_insert_room
.type op1f_insert_room, STT_OBJECT
op1f_insert_room:
    .space 16
.size op1f_insert_room, .-op1f_insert_room

/* Spike: the stock effect's page in tape mode reads a tape track's eight words. At 0x8d515cea (synth) and 0x8d5159da
 * (drum) the page's update loads its block's address into P2 (P2 = 0x119036e0 / 0x119039e0), then adds P1 (the slot
 * times 32). While insert shows a track's stock page, op1f_insert_fxread_synth/_drum holds the track's words less the
 * block, and P1 is set to it, so the sum lands on the track's words. P2 is dead here (the displaced load writes it),
 * so it carries the jump to the room; ASTAT and R0 are kept.
 */
.text
.align 2
.global op1f_insert_fxread_synth_entry
.type op1f_insert_fxread_synth_entry, STT_FUNC
op1f_insert_fxread_synth_entry:
    [--SP] = ASTAT;
    [--SP] = R0;
    P2.H = op1f_insert_fxread_synth;
    P2.L = op1f_insert_fxread_synth;
    R0 = [P2];
    CC = R0 == 0;
    IF CC JUMP .Lfs_go;
    P1 = R0;
.Lfs_go:
    R0 = [SP++];
    ASTAT = [SP++];
    P2.H = op1f_insert_room_synth;
    P2.L = op1f_insert_room_synth;
    JUMP (P2);
.size op1f_insert_fxread_synth_entry, .-op1f_insert_fxread_synth_entry

.global op1f_insert_fxread_drum_entry
.type op1f_insert_fxread_drum_entry, STT_FUNC
op1f_insert_fxread_drum_entry:
    [--SP] = ASTAT;
    [--SP] = R0;
    P2.H = op1f_insert_fxread_drum;
    P2.L = op1f_insert_fxread_drum;
    R0 = [P2];
    CC = R0 == 0;
    IF CC JUMP .Lfd_go;
    P1 = R0;
.Lfd_go:
    R0 = [SP++];
    ASTAT = [SP++];
    P2.H = op1f_insert_room_drum;
    P2.L = op1f_insert_room_drum;
    JUMP (P2);
.size op1f_insert_fxread_drum_entry, .-op1f_insert_fxread_drum_entry

.section .bss
.balign 4
.global op1f_insert_room_synth
.type op1f_insert_room_synth, STT_OBJECT
op1f_insert_room_synth:
    .space 16
.size op1f_insert_room_synth, .-op1f_insert_room_synth
.global op1f_insert_room_drum
.type op1f_insert_room_drum, STT_OBJECT
op1f_insert_room_drum:
    .space 16
.size op1f_insert_room_drum, .-op1f_insert_room_drum
.global op1f_insert_fxread_synth
.type op1f_insert_fxread_synth, STT_OBJECT
op1f_insert_fxread_synth:
    .space 4
.size op1f_insert_fxread_synth, .-op1f_insert_fxread_synth
.global op1f_insert_fxread_drum
.type op1f_insert_fxread_drum, STT_OBJECT
op1f_insert_fxread_drum:
    .space 4
.size op1f_insert_fxread_drum, .-op1f_insert_fxread_drum

/* Spike: the page's update also reads the slot's effect type (P0 = 0x11904794 / 0x119047b4, then P1 = P0 + (P1 << 2),
 * P1 the slot), for the LFO's overlay and as an index after it. While insert shows a track's stock page,
 * op1f_insert_fxtype_synth/_drum hold (the address of a word with the track's type, less the block) >> 2, and P1 is
 * set to it. P0 is dead here (the displaced load writes it) and carries the jump.
 */
.text
.align 2
.global op1f_insert_fxtype_synth_entry
.type op1f_insert_fxtype_synth_entry, STT_FUNC
op1f_insert_fxtype_synth_entry:
    [--SP] = ASTAT;
    [--SP] = R0;
    P0.H = op1f_insert_fxtype_synth;
    P0.L = op1f_insert_fxtype_synth;
    R0 = [P0];
    CC = R0 == 0;
    IF CC JUMP .Lts_go;
    P1 = R0;
    R7 = -1 (X);                /* the slot the LFO's record is compared with: no slot, so a sound's LFO never draws on the track's page; R7 is set again before its next use */
.Lts_go:
    R0 = [SP++];
    ASTAT = [SP++];
    P0.H = op1f_insert_room_tsynth;
    P0.L = op1f_insert_room_tsynth;
    JUMP (P0);
.size op1f_insert_fxtype_synth_entry, .-op1f_insert_fxtype_synth_entry

.global op1f_insert_fxtype_drum_entry
.type op1f_insert_fxtype_drum_entry, STT_FUNC
op1f_insert_fxtype_drum_entry:
    [--SP] = ASTAT;
    [--SP] = R0;
    P0.H = op1f_insert_fxtype_drum;
    P0.L = op1f_insert_fxtype_drum;
    R0 = [P0];
    CC = R0 == 0;
    IF CC JUMP .Ltd_go;
    P1 = R0;
    R7 = -1 (X);                /* the slot the LFO's record is compared with: no slot, so a sound's LFO never draws on the track's page; R7 is set again before its next use */
.Ltd_go:
    R0 = [SP++];
    ASTAT = [SP++];
    P0.H = op1f_insert_room_tdrum;
    P0.L = op1f_insert_room_tdrum;
    JUMP (P0);
.size op1f_insert_fxtype_drum_entry, .-op1f_insert_fxtype_drum_entry

.section .bss
.balign 4
.global op1f_insert_room_tsynth
op1f_insert_room_tsynth:
    .space 16
.global op1f_insert_room_tdrum
op1f_insert_room_tdrum:
    .space 16
.global op1f_insert_fxtype_synth
op1f_insert_fxtype_synth:
    .space 4
.global op1f_insert_fxtype_drum
op1f_insert_fxtype_drum:
    .space 4
