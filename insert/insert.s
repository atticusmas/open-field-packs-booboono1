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
