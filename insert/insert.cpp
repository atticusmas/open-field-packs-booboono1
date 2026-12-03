// Made for OS 1.7.3. The pack `insert`, stage 2: one tape track of 1 to 4 at half its level, picked in the settings
// (shift + COM, T1, PACKS, insert). Off at first, and then nothing is written.
//
// op1f_insert_block runs on the audio thread once a tape block (insert.s), after the resampler wrote each track's own
// output and the stereo sums, and before the firmware's mixer filters the sums. A track's output is after its level and
// pan and is exactly what the sums hold of it. The firmware adds the four outputs in order, saturating after each, so
// the pack makes that sum twice, of the dry outputs and with the wet ones in their places, and the sums become the wet
// one plus whatever the sums held beside the four tracks (8 tracks adds its own). That is exact also where the tape
// clips, unless something beside the four tracks is in a sum that clipped. The track's own output (dry) is only read.
// A change of track glides over 1,024 samples (23 ms).
//
// The base address of the outputs depends on a mode word of the firmware: it is asked every block, never kept.
// No division, no float, no stack to speak of. The frame function says the counts and the cycles on the log.

#include "build_r6e_card.h"

typedef int i32;
typedef unsigned u32;

static const char LOG_FILE[] = "op1f/insert.cpp";
enum { PERIOD_MS = 4000, LINES = 60, SAMPLES = 64, TRACKS = 4, FULL = 1024, TRACK_WORDS = 128 };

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
static volatile u32 clear;                               // the frame function asks for `most` to start again; the audio thread does it
static i32 room[TRACKS][2][SAMPLES];                    // the wet outputs: audio thread only
static u32 said, said_ms, lines, said_total, said_timed;

static inline i32 add_s(i32 a, i32 b) {
    i32 r;
    asm("%0 = %1 + %2 (S);" : "=d"(r) : "d"(a), "d"(b));
    return r;
}

static inline i32 sub_s(i32 a, i32 b) {
    i32 r;
    asm("%0 = %1 - %2 (S);" : "=d"(r) : "d"(a), "d"(b));
    return r;
}

static inline u32 cycles() {
    u32 r;
    asm volatile("%0 = CYCLES;" : "=d"(r));
    return r;
}

// One channel of a track at half: the amount moves from `a` a step a sample towards `target`.
static void half(i32* wet, const i32* dry, i32 a, i32 target) {
    for (int i = 0; i < SAMPLES; ++i) {
        if (a < target) ++a;
        else if (a > target) --a;
        wet[i] = dry[i] - (a == FULL ? dry[i] >> 1 : (dry[i] >> 11) * a);    // never above |dry|: no overflow
    }
}

// The amount a block later.
static inline i32 glide(i32 a, i32 target) {
    if (a < target) return a + SAMPLES > target ? target : a + SAMPLES;
    return a - SAMPLES < target ? target : a - SAMPLES;
}

// The sums made again: the saturated sum of the wet outputs, and what the sums held beside the dry ones.
static void mix(i32* sum, const i32* const* dry, const i32* const* wet) {
    const i32 *d0 = dry[0], *d1 = dry[1], *d2 = dry[2], *d3 = dry[3];
    const i32 *w0 = wet[0], *w1 = wet[1], *w2 = wet[2], *w3 = wet[3];
    for (int i = 0; i < SAMPLES; ++i) {
        i32 d = add_s(add_s(add_s(d0[i], d1[i]), d2[i]), d3[i]);
        i32 w = add_s(add_s(add_s(w0[i], w1[i]), w2[i]), w3[i]);
        sum[i] = add_s(w, sub_s(sum[i], d));
    }
}

extern "C" void op1f_insert_block() {
    ++blocks;
    int now = chosen;
    int work = 0;
    for (int t = 0; t < TRACKS; ++t)
        if (amount[t] || now == t + 1) work = 1;
    if (!work) return;                                  // off: nothing is written
    u32 start = cycles();
    const i32* out = STOCK_TRACK_OUTPUT(0);
    const i32 *dry[2][TRACKS], *wet[2][TRACKS];
    for (int t = 0; t < TRACKS; ++t) {
        i32 target = now == t + 1 ? FULL : 0;
        i32 a = amount[t];
        for (int side = 0; side < 2; ++side) {
            const i32* d = out + t * TRACK_WORDS + side * SAMPLES;
            dry[side][t] = wet[side][t] = d;
            if (a == 0 && target == 0) continue;
            half(room[t][side], d, a, target);
            wet[side][t] = room[t][side];
        }
        amount[t] = glide(a, target);
    }
    mix(SUM_LEFT, dry[0], wet[0]);
    mix(SUM_RIGHT, dry[1], wet[1]);
    u32 spent = cycles() - start;
    if (clear) { clear = 0; most = 0; }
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
    u32 m = most, all = total, n = timed;               // only the audio thread writes these: the line says what was added
    clear = 1;
    op1f_log(3, LOG_FILE, 1, "insert: stage 2, half is track %d (0 off); hook %u times, %u since; %u blocks worked, %u cycles at most, %u in all",
             (int)chosen, count, count - said, n - said_timed, m, all - said_total);
    said_total = all;
    said_timed = n;
    said = count;
}
