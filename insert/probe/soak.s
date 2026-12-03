/* Made for OS 1.7.3. NOT FOR A UNIT. As insert.s, but the call goes to op1f_soak_block (soak.cpp), which checks the pack. */
.text
.align 2
.global op1f_insert_entry
.type op1f_insert_entry, STT_FUNC
op1f_insert_entry:
    [--SP] = RETS;
    [--SP] = R0;
    [--SP] = R1;
    SP += -12;
    CALL op1f_soak_block;
    SP += 12;
    R1 = [SP++];
    R0 = [SP++];
    RETS = [SP++];
    P1.H = op1f_insert_room;
    P1.L = op1f_insert_room;
    JUMP (P1);
.size op1f_insert_entry, .-op1f_insert_entry
.section .bss
.balign 4
.global op1f_insert_room
.type op1f_insert_room, STT_OBJECT
op1f_insert_room:
    .space 16
.size op1f_insert_room, .-op1f_insert_room
