// Made for OS 1.7.3. The pack `insert`, stage 2: one tape track of 1 to 4 at half its level, picked in the settings
// (shift + COM, T1, PACKS, insert). Off at first, and then nothing is written.
//
// op1f_insert_block runs on the audio thread once a tape block (insert.s), after the resampler wrote each track's own
// output and the stereo sums, and before the firmware's mixer filters the sums. A track's output is after its level and
// pan and is exactly what the sums hold of it, so the effect is the sums plus (wet - dry), where wet is half of dry.
// The sums are saturated: where they clipped, the result is near, not exact. The track's own output (dry) is only read.
// A change of track glides over one block (64 samples) and so does not click.
//
// The base address of the outputs depends on a mode word of the firmware: it is asked every block, never kept.
// No division, no float, no stack to speak of. The frame function says the counts and the cycles on the log.

#include "build_r6e_card.h"

typedef int i32;
typedef unsigned u32;

static const char LOG_FILE[] = "op1f/insert.cpp";
enum { PERIOD_MS = 4000, LINES = 60, SAMPLES = 64, TRACKS = 4, FULL = 64 };

typedef i32* (*TrackOutputFn)(int track);               // the address of a track's output: 64 left words, 64 right words
#define STOCK_TRACK_OUTPUT ((TrackOutputFn)0x8f01e3ecu)
#define SUM_LEFT ((i32*)0x119027a0u)
#define SUM_RIGHT ((i32*)0x119028a0u)

extern "C" const Op1fCard op1f_card_insert OP1F_NAMED("op1f_card_insert");
extern "C" void op1f_insert_block() OP1F_NAMED("op1f_insert_block");
extern "C" void insert_frame(const Op1fFrame* now) OP1F_NAMED("insert_frame");

static volatile int chosen;                             // 0 off, 1 to 4 the track: written by the frame function
static i32 amount[TRACKS];                              // 0 (dry) to FULL (wet), one step a sample: audio thread only
static volatile u32 blocks, most, total, timed;         // blocks in all; cycles of the blocks that had work
static u32 said, said_ms, lines;

static inline i32 add_s(i32 a, i32 b) {
    i32 r;
    asm("%0 = %1 + %2 (S);" : "=d"(r) : "d"(a), "d"(b));
    return r;
}

static inline u32 cycles() {
    u32 r;
    asm volatile("%0 = CYCLES;" : "=d"(r));
    return r;
}

// One channel: sum += wet - dry, wet half of dry, the amount moving from `a` a step a sample towards `target`.
static void half(i32* sum, const i32* dry, i32 a, i32 target) {
    for (int i = 0; i < SAMPLES; ++i) {
        if (a < target) ++a;
        else if (a > target) --a;
        i32 minus = a == FULL ? dry[i] >> 1 : (dry[i] >> 7) * a;    // (wet - dry) is -minus
        sum[i] = add_s(sum[i], -minus);                             // |minus| is at most half of full scale
    }
}

extern "C" void op1f_insert_block() {
    ++blocks;
    int now = chosen;
    u32 start = 0;
    int work = 0;
    for (int t = 0; t < TRACKS; ++t) {
        i32 target = now == t + 1 ? FULL : 0;
        i32 a = amount[t];
        if (a == 0 && target == 0) continue;
        if (!work) { work = 1; start = cycles(); }
        const i32* dry = STOCK_TRACK_OUTPUT(t);
        half(SUM_LEFT, dry, a, target);
        half(SUM_RIGHT, dry + SAMPLES, a, target);
        amount[t] = target;                             // 64 samples cover the whole way
    }
    if (!work) return;
    u32 spent = cycles() - start;
    if (spent > most) most = spent;
    total += spent;
    ++timed;
}

extern "C" void insert_frame(const Op1fFrame* now) {
    int p = op1f_option(&op1f_card_insert, 0);
    chosen = p >= 1 && p <= TRACKS ? p : 0;
    if (now->ms - said_ms < (u32)PERIOD_MS) return;
    said_ms = now->ms;
    u32 count = blocks;
    if (count == said || lines >= (u32)LINES) return;
    ++lines;
    u32 m = most, all = total, n = timed;
    most = 0; total = 0; timed = 0;
    op1f_log(3, LOG_FILE, 1, "insert: stage 2, half is track %d (0 off); hook %u times, %u since; %u blocks worked, %u cycles at most, %u in all",
             (int)chosen, count, count - said, n, m, all);
    said = count;
}
