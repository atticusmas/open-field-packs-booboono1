// Made for OS 1.7.3. The pack `insert`, stage 1: the hook, which does nothing to the sound.
//
// op1f_insert_block runs on the audio thread once a tape block (insert.s) and only counts. The frame function, on
// the display thread, says the count on the log: at most one line every 4 seconds, only while the count moves, and
// at most LINES in a start. The log line is the proof that the hook runs; the sound is untouched.

#include "build_m1_card.h"

static const char LOG_FILE[] = "op1f/insert.cpp";
enum { PERIOD_MS = 4000, LINES = 40 };

extern "C" void op1f_insert_block() OP1F_NAMED("op1f_insert_block");
extern "C" void insert_frame(const Op1fFrame* now) OP1F_NAMED("insert_frame");

static volatile unsigned blocks;                        // counted on the audio thread, read on the display thread
static unsigned said, said_ms, lines;

extern "C" void op1f_insert_block() { ++blocks; }

extern "C" void insert_frame(const Op1fFrame* now) {
    if (now->ms - said_ms < (unsigned)PERIOD_MS) return;
    said_ms = now->ms;
    unsigned count = blocks;
    if (count == said || lines >= (unsigned)LINES) return;
    ++lines;
    op1f_log(3, LOG_FILE, 1, "insert: stage 1, the tape mixer's hook ran %u time(s), %u since the last line", count, count - said);
    said = count;
}
