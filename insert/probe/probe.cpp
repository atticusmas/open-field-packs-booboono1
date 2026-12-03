// Made for OS 1.7.3. NOT FOR A UNIT: a check run in the emulator. At the hook's point it compares the four tracks' own
// outputs, added in order with saturation as the resampler adds them, with the stereo sums, sample by sample.

#include "build_m1_card.h"

typedef int i32;
static const char LOG_FILE[] = "op1f/probe.cpp";
extern "C" void op1f_insert_block() OP1F_NAMED("op1f_insert_block");
extern "C" void insert_frame(const Op1fFrame* now) OP1F_NAMED("insert_frame");
typedef i32* (*TrackOutputFn)(int track);
#define STOCK_TRACK_OUTPUT ((TrackOutputFn)0x8f01e3ecu)
#define SUM_LEFT ((const i32*)0x119027a0u)
#define SUM_RIGHT ((const i32*)0x119028a0u)

static volatile unsigned blocks, loud, bad;
static volatile i32 peak[8];
static unsigned said_ms, said, lines;

static inline i32 add_s(i32 a, i32 b) {
    i32 r;
    asm("%0 = %1 + %2 (S);" : "=d"(r) : "d"(a), "d"(b));
    return r;
}

extern "C" void op1f_insert_block() {
    const i32* out = STOCK_TRACK_OUTPUT(0);
    unsigned any = 0, wrong = 0;
    for (int i = 0; i < 64; ++i) {
        for (int side = 0; side < 2; ++side) {
            i32 sum = 0;
            for (int t = 0; t < 4; ++t) {
                i32 v = out[t * 128 + side * 64 + i];
                i32 m = v < 0 ? -(v + 1) : v;
                if (m > peak[2 * t + side]) peak[2 * t + side] = m;
                sum = add_s(sum, v);
                any |= (unsigned)v;
            }
            if (sum != (side ? SUM_RIGHT : SUM_LEFT)[i]) wrong = 1;
        }
    }
    ++blocks;
    if (any) ++loud;
    bad += wrong;
}

extern "C" void insert_frame(const Op1fFrame* now) {
    if (now->ms - said_ms < 1000u || lines >= 60u) return;
    said_ms = now->ms;
    unsigned count = blocks;
    if (count == said) return;
    said = count;
    ++lines;
    op1f_log(3, LOG_FILE, 1, "probe: %u blocks, %u with sound, %u unequal; peaks L/R >>16: %d %d, %d %d, %d %d, %d %d", count, loud, bad,
             peak[0] >> 16, peak[1] >> 16, peak[2] >> 16, peak[3] >> 16, peak[4] >> 16, peak[5] >> 16, peak[6] >> 16, peak[7] >> 16);
    for (int k = 0; k < 8; ++k) peak[k] = 0;
}
