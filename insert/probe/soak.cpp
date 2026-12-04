// Made for OS 1.7.3. NOT FOR A UNIT: the emulator's soak of the pack's own code (insert.cpp is compiled in, as it is).
// Each block: a track is chosen (it changes every few blocks), the sums and outputs are kept, the pack's block runs, and
// every sample is held to a plain model: what the tracks' saturated sum would have been with the chosen track at its
// moving gain, plus what was in the sums besides the four tracks. Now and then the sums are made to clip, by writing
// loud outputs and their saturated sum, as the resampler would. The outputs must come back unchanged.
#include "../insert.cpp"
extern "C" void op1f_soak_block() OP1F_NAMED("op1f_soak_block");
extern "C" void soak_frame(const Op1fFrame* now) OP1F_NAMED("soak_frame");
static i32 before[2][SAMPLES], outs[TRACKS][2][SAMPLES];
static i32 model_amount[TRACKS];
static volatile u32 n_blocks, n_clip_blocks, bad_plain, bad_clip, bad_off, bad_out, clipped_samples, worst_plain, worst_clip;
static u32 seed = 12345, said2;
static inline i32 sub_s2(i32 a, i32 b) { i32 r; asm("%0 = %1 - %2 (S);" : "=d"(r) : "d"(a), "d"(b)); return r; }
static u32 rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static i32 wet_of(i32 dry, i32 a) { return dry - (a == FULL ? dry >> 1 : (dry >> 11) * a); }
extern "C" void op1f_soak_block() {
    u32 n = ++n_blocks;
    if ((n & 7) == 0) { u32 r = (rnd() >> 8) & 7; chosen = r >= 4 ? 0 : (int)r + 1; }
    if ((n & 63) == 0) chosen = 0;
    int loud = (n & 3) == 3;
    int down = (int)((rnd() >> 10) & 7);                // how quiet the loud block is: 0 (clips) to 7, across the 6 dB rule
    tripped = 0;
    late = 0;                                           // the harness is slow: the valve is tried elsewhere
    i32* out = STOCK_TRACK_OUTPUT(0);
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < SAMPLES; ++i) {
            i32 chain = 0, ext = (n & 16) ? (i32)(rnd() >> 6) - (1 << 25) : 0;
            for (int t = 0; t < TRACKS; ++t) {
                i32* o = out + t * 128 + s * SAMPLES + i;
                if (loud) *o = (i32)rnd() >> down;
                outs[t][s][i] = *o;
                chain = add_s(chain, *o);
            }
            i32* sum = (s ? SUM_RIGHT : SUM_LEFT) + i;
            if (loud) *sum = add_s(chain, ext);
            before[s][i] = *sum;
        }
    int pick = chosen, work = 0;
    for (int t = 0; t < TRACKS; ++t) if (model_amount[t] || pick == t + 1) work = 1;
    op1f_insert_block();
    u32 clip = 0, bp = 0, bc = 0;
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < SAMPLES; ++i) {
            i32 chain = 0, wet = 0; u32 clipped = 0;
            for (int t = 0; t < TRACKS; ++t) {
                i32 a = model_amount[t], to = pick == t + 1 ? FULL : 0;
                a = a < to ? (a + i + 1 > to ? to : a + i + 1) : (a - i - 1 < to ? to : a - i - 1);
                i32 d = outs[t][s][i];
                if (out[t * 128 + s * SAMPLES + i] != d) ++bad_out;
                i32 c2 = add_s(chain, d);
                if (c2 == 0x7fffffff || c2 == (i32)0x80000000) clipped = 1;
                chain = c2;
                wet = add_s(wet, wet_of(d, a));
            }
            i32 b = before[s][i];
            if (b == 0x7fffffff || b == (i32)0x80000000) clipped = 1;
            i32 got = (s ? SUM_RIGHT : SUM_LEFT)[i];
            if (!work) { if (got != b) ++bad_off; continue; }
            i32 want = add_s(wet, sub_s2(b, chain));
            i32 e = sub_s2(got, want); u32 m = (u32)(e < 0 ? -e : e);
            if (clipped) { ++clip; if (m > 2) ++bc; if (m > worst_clip) worst_clip = m; }
            else { if (m > 0) ++bp; if (m > worst_plain) worst_plain = m; }
        }
    for (int t = 0; t < TRACKS; ++t) { i32 to = pick == t + 1 ? FULL : 0, m = model_amount[t]; for (int i = 0; i < SAMPLES; ++i) m += m < to ? 1 : m > to ? -1 : 0; model_amount[t] = m; }
    clipped_samples += clip; if (clip) ++n_clip_blocks;
    bad_plain += bp; bad_clip += bc;
}
extern "C" void soak_frame(const Op1fFrame* now) {
    int keep = chosen; insert_frame(now); chosen = keep;
    if (now->ms - said2 < 4000u) return;
    said2 = now->ms;
    op1f_log(3, "op1f/soak.cpp", 1, "soak: %u blocks, plain bad %u (worst %08x), clipped samples %u in %u blocks, bad %u (worst %08x), off bad %u, outputs changed %u",
             n_blocks, bad_plain, worst_plain, clipped_samples, n_clip_blocks, bad_clip, worst_clip, bad_off, bad_out);
}
