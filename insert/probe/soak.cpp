// Made for OS 1.7.3. NOT FOR A UNIT: the emulator's soak of the pack's own code (insert.cpp is compiled in, as it is).
// Each block: the slots change every few blocks, the sums and outputs are kept, the pack's block runs, and every sample
// of the sums is held to a plain model: the saturated sum of the four tracks with the wet outputs in their places, plus
// what was in the sums besides the four tracks. A steady LEVEL's wet output is held to its own arithmetic. Every fourth
// block is loud, at eight levels across the 6 dB rule, with the sums as the resampler would make them. The outputs must
// come back unchanged, and with every slot off so must the sums.
#include "../insert.cpp"
extern "C" void op1f_soak_block() OP1F_NAMED("op1f_soak_block");
extern "C" void soak_frame(const Op1fFrame* now) OP1F_NAMED("soak_frame");
static i32 before[2][SAMPLES], outs[TRACKS][2][SAMPLES];
static volatile u32 n_blocks, n_work, bad_plain, bad_clip, bad_off, bad_out, bad_level, clipped_samples, worst;
static u32 seed = 12345, said2;
static u32 rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
extern "C" void op1f_soak_block() {
    u32 n = ++n_blocks;
    if ((n & 7) == 0) {
        Want* w = &want[(rnd() >> 8) & 3];
        u32 r = (rnd() >> 8) & 7;
        w->type = r < 3 ? 1 : r < 6 ? 2 : 0;
        w->a = (int)((rnd() >> 9) & 127);               // beyond the ends too: the pack holds them
        w->b = (int)((rnd() >> 9) & 15);
        w->amount = (rnd() >> 8) & 1 ? 64 : (int)((rnd() >> 9) & 127);
    }
    if ((n & 1023) > 900) for (int t = 0; t < TRACKS; ++t) want[t].type = 0;
    int loud = (n & 3) == 3, down = (int)((rnd() >> 10) & 7);
    tripped = 0;
    late = 0;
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
    i32 was[TRACKS];
    int on[TRACKS], any = 0, steady[TRACKS];
    for (int t = 0; t < TRACKS; ++t) { was[t] = slot[t].amount; steady[t] = slot[t].type == 2 && want[t].type == 2 && was[t] == FULL && want[t].amount >= 64 && slot[t].state[0][0] == 0x40000000 && want[t].a == 32; }
    op1f_insert_block();
    for (int t = 0; t < TRACKS; ++t) { on[t] = slot[t].type != 0 && (was[t] || slot[t].amount); any |= on[t]; }
    u32 clip = 0;
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < SAMPLES; ++i) {
            i32 chain = 0, wet = 0;
            u32 clipped = 0;
            for (int t = 0; t < TRACKS; ++t) {
                i32 d = outs[t][s][i];
                if (out[t * 128 + s * SAMPLES + i] != d) ++bad_out;
                i32 w = on[t] ? room[t][s][i] : d;
                if (steady[t] && w != mult_t(d, 0x40000000)) ++bad_level;
                chain = add_s(chain, d);
                wet = add_s(wet, w);
                if (chain == 0x7fffffff || chain == (i32)0x80000000 || wet == 0x7fffffff || wet == (i32)0x80000000) clipped = 1;
            }
            i32 b = before[s][i], got = (s ? SUM_RIGHT : SUM_LEFT)[i];
            if (b == 0x7fffffff || b == (i32)0x80000000) clipped = 1;
            if (!any) { if (got != b) ++bad_off; continue; }
            i32 e = sub_s(got, add_s(wet, sub_s(b, chain)));
            u32 m = (u32)(e < 0 ? -e : e);
            if (m > worst) worst = m;
            if (clipped) { ++clip; if (m) ++bad_clip; }
            else if (m) ++bad_plain;
        }
    if (any) ++n_work;
    clipped_samples += clip;
}
extern "C" void soak_frame(const Op1fFrame* now) {
    Want keep[TRACKS];
    for (int t = 0; t < TRACKS; ++t) { keep[t].type = want[t].type; keep[t].a = want[t].a; keep[t].b = want[t].b; keep[t].amount = want[t].amount; }
    insert_frame(now);
    for (int t = 0; t < TRACKS; ++t) { want[t].type = keep[t].type; want[t].a = keep[t].a; want[t].b = keep[t].b; want[t].amount = keep[t].amount; }
    if (now->ms - said2 < 4000u) return;
    said2 = now->ms;
    op1f_log(3, "op1f/soak.cpp", 1, "soak: %u blocks, %u worked, plain bad %u, clipped samples %u bad %u, worst %08x, level bad %u, off bad %u, outputs changed %u",
             n_blocks, n_work, bad_plain, clipped_samples, bad_clip, worst, bad_level, bad_off, bad_out);
}
