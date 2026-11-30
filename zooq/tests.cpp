// Tests of eq_filter.h on a computer, against the same filters in double precision. Not part of the pack.
//
//   clang++ -std=c++11 -O2 -Wall -o /tmp/eq_tests tests.cpp && /tmp/eq_tests
//
// Each test prints its worst figure and PASS or FAIL; the program answers the number of failures.
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <algorithm>

#include "eq_filter.h"

static const double RATE = 44100.0, FULL = 2147483648.0;
static const double CUT_Q[3][3] = { { 0.70710678, 0, 0 }, { 0.5411961, 1.3065630, 0 }, { 0.5176381, 0.70710678, 1.9318517 } };
static const double RES[4] = { 1.0, 1.5, 2.5, 4.0 };
static int failures = 0;

static double hz(int step) { return 20.0 * std::pow(2.0, step / 24.0); }
static double coef_value(EqCoef k) { return k.m * std::pow(2.0, -(31 + k.n)); }

static void verdict(const char* what, double worst, double limit, const char* unit) {
    bool ok = worst <= limit;
    if (!ok) ++failures;
    std::printf("%-58s worst %10.4g %-6s (limit %g)  %s\n", what, worst, unit, limit, ok ? "PASS" : "FAIL");
}

// ---------------------------------------------------------------- the reference, in doubles

struct RefCut {
    int sections; double G; double a1[3], a2[3], a3[3], k[3];
    double s1[3], s2[3];
};

static void ref_set(RefCut& r, int step, int slope, int res) {
    double g = std::tan(M_PI * hz(step) / RATE);
    r.sections = slope == 0 ? 0 : slope == 1 ? 1 : slope == 2 ? 2 : 3;
    r.G = g / (1 + g);
    for (int s = 0; s < r.sections; ++s) {
        double q = CUT_Q[slope - 1][s];
        if (s == r.sections - 1) q = std::fmin(q * RES[res], 8.0);
        double k = 1 / q;
        r.k[s] = k;
        r.a1[s] = 1 / (1 + g * (g + k));
        r.a2[s] = g * r.a1[s];
        r.a3[s] = g * r.a2[s];
    }
}

static double ref_run(RefCut& r, double x, bool high) {
    if (r.sections == 0) {
        double v = r.G * (x - r.s1[0]);
        double lp = v + r.s1[0];
        r.s1[0] = lp + v;
        return high ? x - lp : lp;
    }
    for (int s = 0; s < r.sections; ++s) {
        double v3 = x - r.s2[s];
        double v1 = r.a1[s] * r.s1[s] + r.a2[s] * v3;
        double v2 = r.s2[s] + r.a2[s] * r.s1[s] + r.a3[s] * v3;
        r.s1[s] = 2 * v1 - r.s1[s];
        r.s2[s] = 2 * v2 - r.s2[s];
        x = high ? x - r.k[s] * v1 - v2 : v2;
    }
    return x;
}

// ---------------------------------------------------------------- running the integer filter like the pack does

struct Runner {
    EqCut cut; EqCutState st; bool high;
    void set(int step, int slope, int res) { cut = eq_cut((u32)step, (u32)slope, (u32)res); }
    double settled = 0;                                  // the largest state cleared by the silence rule, in FS
    void block(int* x, u32 n) {
        u32 silent = eq_silent(x, n);
        eq_in(x, n);
        if (high) eq_cut_run<EQ_HIGH>(x, n, 0, cut, st); else eq_cut_run<EQ_LOW>(x, n, 0, cut, st);
        eq_out(x, n);
        if (silent) {
            EqCutState before = st;
            eq_cut_settle(st, 0);
            for (int s = 0; s < EQ_SECTIONS; ++s)
                if (st.s1[s][0] == 0 && st.s2[s][0] == 0)
                    settled = std::fmax(settled, std::fmax(std::fabs((double)before.s1[s][0]), std::fabs((double)before.s2[s][0])) / EQ_FULL);
        }
    }
};

static int to_q31(double v) {
    double s = v * FULL;
    if (s > FULL - 1) s = FULL - 1;
    if (s < -FULL) s = -FULL;
    return (int)std::lrint(s);
}

static uint32_t rng = 12345;
static double noise() { rng = rng * 1664525u + 1013904223u; return ((int32_t)rng) / FULL; }

// One run: a signal function, both filters, optional coefficient changes every block. Returns the worst sample
// difference in full-scale units and counts wraps: samples whose sign is wrong while the reference is loud.
struct Outcome { double worst_diff; int wraps; double out_rms_fixed, out_rms_ref; double peak; double in_rms; };

template <class Signal, class Change>
static Outcome run(int step, int slope, int res, bool high, int blocks, Signal signal, Change change) {
    Runner f; f.high = high; eq_cut_clear(f.st); f.set(step, slope, res);
    RefCut r = {}; ref_set(r, step, slope, res);
    Outcome o = { 0, 0, 0, 0, 0, 0 };
    int x[64]; double ref[64]; long t = 0; long counted = 0;
    for (int b = 0; b < blocks; ++b) {
        int nstep = step, nslope = slope, nres = res;
        if (change(b, nstep, nslope, nres)) { f.set(nstep, nslope, nres); ref_set(r, nstep, nslope, nres); }
        for (int i = 0; i < 64; ++i, ++t) {
            double v = signal(t);
            x[i] = to_q31(v);
            double y = ref_run(r, x[i] / FULL, high);
            ref[i] = std::fmax(-1.0, std::fmin(1.0, y));
        }
        f.block(x, 64);
        for (int i = 0; i < 64; ++i) {
            double y = x[i] / FULL;
            double d = std::fabs(y - ref[i]);
            if (b >= blocks / 4) {                       // after the start
                if (d > o.worst_diff) o.worst_diff = d;
                o.out_rms_fixed += y * y; o.out_rms_ref += ref[i] * ref[i]; ++counted;
                if (std::fabs(ref[i]) > 0.5 && (y > 0) != (ref[i] > 0)) ++o.wraps;
            }
            if (std::fabs(y) > o.peak) o.peak = std::fabs(y);
        }
    }
    o.out_rms_fixed = std::sqrt(o.out_rms_fixed / (counted ? counted : 1));
    o.out_rms_ref = std::sqrt(o.out_rms_ref / (counted ? counted : 1));
    o.in_rms = std::sqrt(o.in_rms / (counted ? counted : 1));
    return o;
}

static bool no_change(int, int&, int&, int&) { return false; }

static const int STEPS_TRIED[] = { 14, 56, 111, 159, 207, 231 };
static const char* SLOPE_NAME[4] = { "6", "12", "24", "36" };

// ---------------------------------------------------------------- the other kinds and the whole EQ, in doubles

static const double BELL_Q[4] = { 0.5, 1.0, 2.0, 4.0 }, SHELF_Q[4] = { 0.5, 0.7, 1.0, 1.4 };

struct RefBand {
    int kind; RefCut cut;
    double a1, a2, a3, m0, m1, m2, s1, s2;
};

static double gain_a(int gain) { return std::pow(10.0, (gain - 24) / 2.0 / 40.0); }

static void refb_set(RefBand& r, int kind, int step, int q, int gain) {
    r.kind = kind;
    if (kind >= EQ_HP6 && kind <= EQ_LP36) { ref_set(r.cut, step, (kind - 1) & 3, q); return; }
    if (kind == EQ_OFF) return;
    double g = std::tan(M_PI * hz(step) / RATE), A = gain_a(gain);
    bool shelf = kind == EQ_LSHELF || kind == EQ_HSHELF;
    double Q = shelf ? SHELF_Q[q] : BELL_Q[q], k = 1 / Q;
    r.m0 = 1; r.m1 = 0; r.m2 = 0;
    if (kind == EQ_BELL) { k = 1 / (Q * A); r.m1 = k * (A * A - 1); }
    else if (kind == EQ_NOTCH) r.m1 = -k;
    else if (kind == EQ_BPASS) { r.m0 = 0; r.m1 = k; }
    else if (kind == EQ_LSHELF) { g /= std::sqrt(A); r.m1 = k * (A - 1); r.m2 = A * A - 1; }
    else { g *= std::sqrt(A); r.m0 = A * A; r.m1 = k * (1 - A) * A; r.m2 = 1 - A * A; }
    r.a1 = 1 / (1 + g * (g + k)); r.a2 = g * r.a1; r.a3 = g * r.a2;
}

static double refb_run(RefBand& r, double x) {
    if (r.kind == EQ_OFF) return x;
    if (r.kind <= EQ_LP36) return ref_run(r.cut, x, r.kind < EQ_LP6);
    double v3 = x - r.s2, v1 = r.a1 * r.s1 + r.a2 * v3, v2 = r.s2 + r.a2 * r.s1 + r.a3 * v3;
    r.s1 = 2 * v1 - r.s1; r.s2 = 2 * v2 - r.s2;
    return r.m0 * x + r.m1 * v1 + r.m2 * v2;
}

// The four bands as the EQ runs them: held at twice full scale between two bands that run, at full scale at the end.
static double ref_chain(RefBand* r, double x) {
    bool ran = false;
    for (int i = 0; i < 4; ++i) {
        if (r[i].kind == EQ_OFF) continue;
        if (ran) x = std::fmax(-2.0, std::fmin(2.0, x));
        x = refb_run(r[i], x);
        ran = true;
    }
    return std::fmax(-1.0, std::fmin(1.0, x));
}

// The kinds each band offers, in the order press and turn steps through them, and its range of steps.
static const int OFFERS[4][6] = { { EQ_LSHELF, EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36, EQ_NOTCH }, { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF, -1, -1 },
                                  { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_HSHELF, -1, -1 }, { EQ_HSHELF, EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36, EQ_NOTCH } };
static const int OFFERED[4] = { 6, 4, 4, 6 }, LEAST[4] = { 14, 48, 48, 159 }, MOST[4] = { 111, 222, 222, 231 };

// Runs the EQ and the reference on a signal for some blocks at four settings; the worst difference after the start
// and the wraps (samples of the wrong sign where the reference is above half full scale).
template <class Signal>
static Outcome run_eq(const EqSet* set, int blocks, Signal signal, int* most_sections) {
    static Eq e; eq_clear(e);
    RefBand r[4] = {};
    for (int i = 0; i < 4; ++i) refb_set(r[i], (int)set[i].kind, (int)set[i].step, (int)set[i].q, (int)set[i].gain);
    Outcome o = { 0, 0, 0, 0, 0, 0 };
    int l[64], rr[64]; double ref[64]; long t = 0, counted = 0;
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 64; ++i, ++t) {
            l[i] = rr[i] = to_q31(signal(t));
            ref[i] = ref_chain(r, l[i] / FULL);
            if (b >= blocks / 4) o.in_rms += (l[i] / FULL) * (l[i] / FULL);
        }
        eq_block(e, l, rr, 64, set, b == 0);
        if (most_sections) *most_sections = std::max(*most_sections, (int)e.ran);
        for (int i = 0; i < 64; ++i) {
            double y = l[i] / FULL, d = std::fabs(y - ref[i]);
            if (rr[i] != l[i]) ++o.wraps;                // the two sides must agree
            if (b >= blocks / 4) {
                o.worst_diff = std::fmax(o.worst_diff, d);
                o.out_rms_fixed += y * y; o.out_rms_ref += ref[i] * ref[i]; ++counted;
                if (std::fabs(ref[i]) > 0.5 && (y > 0) != (ref[i] > 0)) ++o.wraps;
            }
            o.peak = std::fmax(o.peak, std::fabs(y));
        }
    }
    o.out_rms_fixed = std::sqrt(o.out_rms_fixed / (counted ? counted : 1));
    o.out_rms_ref = std::sqrt(o.out_rms_ref / (counted ? counted : 1));
    o.in_rms = std::sqrt(o.in_rms / (counted ? counted : 1));
    return o;
}

// One band of the four-band EQ (band 0) at a kind, a step, a Q and a gain; the other three off.
static void one_band(Eq& e, int* l, int* r, int step, int kind, int q, int gain, bool fresh) {
    EqSet s[4] = { { (u32)step, (u32)kind, (u32)q, (u32)gain }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
    eq_block(e, l, r, 64, s, fresh);
}

// ---------------------------------------------------------------- the metering (N. to R.)

static const double METER_FS = (double)EQ_FULL;          // full scale inside the EQ, 2^26

// The checksum of version 8's sound (eq_block's output): made by the routine below, built against the version 8 sources
// (commit bfe1e10's eq_filter.h and eq_tables.h, kept in the session scratchpad, never in a repository).
static const u32 EQ_V8_SUM = 0x6bd3c43cu;

// Q. The checksum of the sound: FNV-1a of 32 bits over every output sample of both sides, in order, of the runs below.
static u32 sum_run(Eq& e, const EqSet* s, u32 h) {
    u32 keep = rng;
    rng = 12345;
    for (int b = 0; b < 40; ++b) {
        int l[64], r[64];
        for (int i = 0; i < 64; ++i) { l[i] = to_q31(0.5 * noise()); r[i] = to_q31(0.5 * noise()); }
        eq_block(e, l, r, 64, s, b == 0);
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < 64; ++i) {
                u32 v = (u32)(side ? r[i] : l[i]);
                for (int k = 0; k < 4; ++k) { h ^= (v >> (8 * k)) & 255u; h *= 16777619u; }
            }
    }
    rng = keep;
    return h;
}

static u32 sound_sum() {
    static Eq e;
    const u32 gains[3] = { 0, 36, 48 };
    u32 h = 2166136261u;
    for (int b = 0; b < 4; ++b)                          // each band alone, each kind it offers, three gains
        for (int k = 0; k < OFFERED[b]; ++k)
            for (int gi = 0; gi < 3; ++gi) {
                EqSet s[4] = { { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
                s[b].step = (u32)((LEAST[b] + MOST[b]) / 2);
                s[b].kind = (u32)OFFERS[b][k];
                s[b].q = 1;
                s[b].gain = gains[gi];
                h = sum_run(e, s, h);
            }
    for (int k = 0; k < 6; ++k) {                        // all four together
        EqSet s[4];
        for (int b = 0; b < 4; ++b) {
            s[b].step = (u32)((LEAST[b] + MOST[b]) / 2);
            s[b].kind = (u32)OFFERS[b][k % OFFERED[b]];
            s[b].q = 3;
            s[b].gain = 48;
        }
        h = sum_run(e, s, h);
    }
    return h;
}

// ---------------------------------------------------------------- the fades against version 9 (S. and T.)

// Everything between the two g10 marks is built twice with the same text: here, against the sources of this checkout, and in
// the session scratchpad (g10-v9), against the version 9 sources (commit 1f73737's eq_filter.h and eq_tables.h, with one line
// added that counts the sections worked out), where it made the figures EQ_V9_... below. Neither copy is ever in a repository.

// g10 shared begin
static u32 fade_fnv(u32 h, u32 v) {
    for (int k = 0; k < 4; ++k) { h ^= (v >> (8 * k)) & 255u; h *= 16777619u; }
    return h;
}

// Part 1's setting at block b: blue (step 56) HP24 at 0 to 49, HP36 at 50, HP24 at 58 (inside its own fade), HP36 at 66, HP24
// at 140 and HP36 at 220; ochre and grey bells at +12 dB; red LP36. With `fades` false blue stays HP24. With `moving` every
// step moves by one a block, to and fro like a triangle: blue 40 to 80, ochre 90 to 130, grey 140 to 180, red 180 to 220.
static void part1_set(int b, bool fades, bool moving, EqSet* set) {
    static const int STEPS[4] = { 56, 111, 159, 207 }, LO[4] = { 40, 90, 140, 180 };
    for (int i = 0; i < 4; ++i) {
        int p = b % 80;
        set[i].step = (u32)(moving ? LO[i] + (p <= 40 ? p : 80 - p) : STEPS[i]);
    }
    bool hp36 = b >= 220 || (b >= 66 && b < 140) || (b >= 50 && b < 58);
    set[0].kind = fades && hp36 ? EQ_HP36 : EQ_HP24; set[0].q = 3; set[0].gain = 24;
    set[1].kind = EQ_BELL; set[1].q = 1; set[1].gain = 48;
    set[2].kind = EQ_BELL; set[2].q = 1; set[2].gain = 48;
    set[3].kind = EQ_LP36; set[3].q = 3; set[3].gain = 24;
}

struct FadeSum {
    u32 sound, levels;                                   // FNV-1a over the output of both sides, and over e.peak after each block
    u32 flips[5];                                        // part 1: the sections worked out in blocks 50, 58, 66, 140 and 220
    u32 quiet;                                           // part 1: the sections worked out in its other blocks after block 0
    u32 over;                                            // parts 2 to 4: fade-start blocks that worked out more than the bound
    u32 starts;                                          // parts 2 to 4: the fade-start blocks seen
};

// One part: its blocks on noise (rng 12345), left then right a frame, a fresh EQ at its first block. sets(b, set) gives
// block b's four settings. Hashes the output and the levels into r; part 1 keeps its sections worked out, parts 2 to 4 check
// each fade-start block against the bound: the new kind's sections, plus the old kind's when the band was idle the block before.
template <class Sets>
static void fade_part(FadeSum& r, int part, int blocks, Sets sets) {
    static Eq e;
    u32 keep = rng;
    rng = 12345;
    for (int b = 0; b < blocks; ++b) {
        EqSet set[4];
        sets(b, set);
        int l[64], rr[64];
        for (int i = 0; i < 64; ++i) { l[i] = to_q31(0.5 * noise()); rr[i] = to_q31(0.5 * noise()); }
        u32 idle[4];
        for (int i = 0; i < 4; ++i) idle[i] = e.band[i].idle;    // the block before's: this block's loop has not set it
        u32 before = eq_worked;
        eq_block(e, l, rr, 64, set, b == 0);
        u32 worked = eq_worked - before;
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < 64; ++i) r.sound = fade_fnv(r.sound, (u32)(side ? rr[i] : l[i]));
        for (int i = 0; i < 4; ++i) r.levels = fade_fnv(r.levels, e.peak[i]);
        if (part == 1) {
            static const int AT[5] = { 50, 58, 66, 140, 220 };
            bool flip = false;
            for (int k = 0; k < 5; ++k) if (b == AT[k]) { r.flips[k] = worked; flip = true; }
            if (!flip && b != 0) r.quiet += worked;
        } else {
            for (int i = 0; i < 4; ++i)
                if (e.band[i].fade == 1u) {                      // this block started this band's fade
                    ++r.starts;
                    if (worked > eq_sections_of(e.band[i].c) + (idle[i] ? eq_sections_of(e.band[i].o) : 0u)) ++r.over;
                }
        }
    }
    rng = keep;
}

// Parts 2 and 3 (480 blocks): every band at Q 1 and `gain`, each at its first kind; at block 24 m, for m 1 to 19, band
// (m - 1) mod 4 steps to its next kind in OFFERS order. Part 4: the first kinds, then all four to their third at block 20.
struct StepKinds {
    int idx[4]; u32 gain;
    StepKinds(u32 g) : gain(g) { for (int i = 0; i < 4; ++i) idx[i] = 0; }
    void operator()(int b, EqSet* set) {
        if (b > 0 && b % 24 == 0 && b / 24 <= 19) { int i = (b / 24 - 1) % 4; idx[i] = (idx[i] + 1) % OFFERED[i]; }
        static const int STEPS[4] = { 56, 111, 159, 207 };
        for (int i = 0; i < 4; ++i) { set[i].step = (u32)STEPS[i]; set[i].kind = (u32)OFFERS[i][idx[i]]; set[i].q = 1; set[i].gain = gain; }
    }
};

static FadeSum fade_sum() {
    FadeSum r = {};
    r.sound = r.levels = 2166136261u;
    fade_part(r, 1, 300, [](int b, EqSet* set) { part1_set(b, true, false, set); });
    { StepKinds s(24); fade_part(r, 2, 480, s); }
    { StepKinds s(48); fade_part(r, 3, 480, s); }
    fade_part(r, 4, 100, [](int b, EqSet* set) {
        static const int STEPS[4] = { 56, 111, 159, 207 };
        for (int i = 0; i < 4; ++i) { set[i].step = (u32)STEPS[i]; set[i].kind = (u32)OFFERS[i][b >= 20 ? 2 : 0]; set[i].q = 1; set[i].gain = 48; }
    });
    return r;
}

// Part 1's setting with every step moving, 300 blocks. On noise (left then right a frame, rng 12345): *sum is the FNV-1a of 32
// bits over every output sample of both sides in order, and raw (when not 0) gets those samples block by block as 32-bit
// words, 64 left and then 64 right. On a sine of 0.3 of full scale at 220 Hz, the same on both sides: *step is the largest
// frame-to-frame step of the left side after block 20, as a fraction of full scale. Either way *most is the most sections
// worked out in one block after block 0. fades false keeps blue at HP24 throughout (the corners move, no kind changes).
static void glide_run(bool fades, bool sine, FILE* raw, u32* sum, double* step, u32* most) {
    static Eq e;
    u32 keep = rng, h = 2166136261u, worst = 0;
    rng = 12345;
    double w = 2 * M_PI * 220 / RATE, big = 0, last = 0;
    long t = 0;
    for (int b = 0; b < 300; ++b) {
        EqSet set[4];
        part1_set(b, fades, true, set);
        int l[64], rr[64];
        for (int i = 0; i < 64; ++i, ++t) {
            if (sine) l[i] = rr[i] = to_q31(0.3 * std::sin(w * t));
            else { l[i] = to_q31(0.5 * noise()); rr[i] = to_q31(0.5 * noise()); }
        }
        u32 before = eq_worked;
        eq_block(e, l, rr, 64, set, b == 0);
        if (b > 0 && eq_worked - before > worst) worst = eq_worked - before;   // block 0 starts fresh: every filter at once
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < 64; ++i) h = fade_fnv(h, (u32)(side ? rr[i] : l[i]));
        if (raw) { fwrite(l, 4, 64, raw); fwrite(rr, 4, 64, raw); }
        for (int i = 0; i < 64; ++i) {
            double y = l[i] / FULL;
            if (b > 20) big = std::fmax(big, std::fabs(y - last));
            last = y;
        }
    }
    rng = keep;
    *sum = h; *step = big; *most = worst;
}
// g10 shared end

// Version 9's figures, made by the routines above (fade_sum, and glide_run without fades) built against commit 1f73737's
// eq_filter.h and eq_tables.h in the session scratchpad (g10-v9, with one line added that counts the sections worked out;
// never in a repository): the checksums of its output and of its levels over the four parts, and of the sound with the
// corners moving and blue's kind never changing.
static const u32 EQ_V9_FADE_SUM = 0xd7f52b74u;
static const u32 EQ_V9_FADE_LEVELS = 0x63f8ec29u;
static const u32 EQ_V9_NOFADE_SUM = 0x28c073b4u;
// And glide_run's noise with fades (blue's kind changing while every corner moves), made the same way: 0xbd1b8fd0.
static const u32 EQ_V9_GLIDE_SUM = 0xbd1b8fd0u;
// With pacing a filter only moved by a glide waits while its block has no room (eq_filt_paced, EQ_WORK_MOST sections), so
// with the knobs moving the sound is no longer version 9's: these are the paced sound's, made by the routines above with pacing.
static const u32 EQ_PACED_NOFADE_SUM = 0xe4f31846u;
static const u32 EQ_PACED_GLIDE_SUM = 0x23427edau;

// Runs the EQ and, beside it, the reference in doubles band by band (held at twice full scale between two bands that run,
// as eq_block holds it). In each block the level of every band is compared with the most |out - in| of the reference over
// the frames the metering looks at (j x 4 + the block's number & 3). Answers the worst figure by which e.peak is off the
// reference, less 0.1 percent of the reference's level, in full-scale units; top[b] is the most of e.peak[b] over the last
// 16 blocks and ref_top[b] the same of the reference.
template <class Signal>
static double meter_check(const EqSet* set, int blocks, Signal signal, double* top, double* ref_top = 0) {
    static Eq e; eq_clear(e);
    RefBand r[4] = {};
    for (int i = 0; i < 4; ++i) refb_set(r[i], (int)set[i].kind, (int)set[i].step, (int)set[i].q, (int)set[i].gain);
    double worst = 0;
    for (int i = 0; i < 4; ++i) { top[i] = 0; if (ref_top) ref_top[i] = 0; }
    long t = 0;
    for (int b = 0; b < blocks; ++b) {
        int l[64], rr[64]; double lvl[4] = { 0, 0, 0, 0 };
        for (int i = 0; i < 64; ++i, ++t) {
            l[i] = rr[i] = to_q31(signal(t));
            double x = l[i] / FULL; bool ran = false;
            for (int k = 0; k < 4; ++k) {
                if (r[k].kind == EQ_OFF) continue;
                if (ran) x = std::fmax(-2.0, std::fmin(2.0, x));
                double y = refb_run(r[k], x);
                if ((i & 3) == (b & 3)) lvl[k] = std::fmax(lvl[k], std::fabs(y - x));
                x = y; ran = true;
            }
        }
        eq_block(e, l, rr, 64, set, b == 0);
        for (int k = 0; k < 4; ++k) {
            double got = e.peak[k] / METER_FS;
            worst = std::fmax(worst, std::fabs(got - lvl[k]) - 0.001 * lvl[k]);
            if (b >= blocks - 16) { top[k] = std::fmax(top[k], got); if (ref_top) ref_top[k] = std::fmax(ref_top[k], lvl[k]); }
        }
    }
    return worst;
}

static EqSet band_off() { EqSet s = { 0, EQ_OFF, 0, 24 }; return s; }

int main() {
    // A. The coefficients against their exact values, over every step, slope and resonance.
    {
        double worst = 0;
        for (int step = 0; step < EQ_STEPS; ++step)
            for (int slope = 1; slope < 4; ++slope)
                for (int res = 0; res < 4; ++res) {
                    EqCut c = eq_cut(step, slope, res);
                    RefCut r = {}; ref_set(r, step, slope, res);
                    for (int s = 0; s < c.sections; ++s) {
                        double e1 = std::fabs(coef_value(c.svf[s].b) / (1 - r.a1[s]) - 1);
                        double e2 = std::fabs(coef_value(c.svf[s].a2) / r.a2[s] - 1);
                        double e3 = std::fabs(coef_value(c.svf[s].g) * r.a1[s] / r.a2[s] - 1);
                        worst = std::fmax(worst, std::fmax(e1, std::fmax(e2, e3)));
                    }
                }
        verdict("A. 1-a1, a2, g against exact, every step/slope/res", worst, 1e-4, "rel");
        double wp = 0;
        for (int step = 0; step < EQ_STEPS; ++step) {
            EqCut c = eq_cut(step, 0, 0);
            double g = std::tan(M_PI * hz(step) / RATE);
            wp = std::fmax(wp, std::fabs(coef_value(c.pole.G) / (g / (1 + g)) - 1));
        }
        verdict("A. one-pole G against exact, every step", wp, 1e-4, "rel");
    }

    // B. The response: a sine of a quarter of full scale at the corner times 1/4 to 4, the gain against the
    // reference's, in dB, where the reference is above -80 dB.
    {
        double worst = 0;
        const double ratio[] = { 0.25, 0.5, 1, 2, 4 };
        for (int high = 0; high < 2; ++high)
            for (int si = 0; si < 6; ++si)
                for (int slope = 0; slope < 4; ++slope)
                    for (int res = 0; res < (slope ? 4 : 1); ++res)
                        for (double rt : ratio) {
                            int step = STEPS_TRIED[si];
                            double f = hz(step) * rt;
                            if (f > 20000) continue;
                            double w = 2 * M_PI * f / RATE;
                            Outcome o = run(step, slope, res, high, 1400, [&](long t) { return 0.25 * std::sin(w * t); }, no_change);
                            if (o.out_rms_ref < 0.25 / std::sqrt(2.0) * 1e-3) continue;   // above -60 dB
                            double db = 20 * std::log10(o.out_rms_fixed / o.out_rms_ref);
                            if (std::fabs(db) > worst) worst = std::fabs(db);
                            static int told = 0;
                            if (std::fabs(db) > 0.05 && told++ < 25)
                                std::printf("   B: %s %s dB/oct res %d at %.0f Hz, sine at %.0f Hz: %+.3f dB (ref level %.1f dB)\n",
                                            high ? "hp" : "lp", SLOPE_NAME[slope], res, hz(step), f, db,
                                            20 * std::log10(o.out_rms_ref / (0.25 / std::sqrt(2.0))));
                        }
        verdict("B. gain against reference, where above -60 dB", worst, 0.05, "dB");
    }

    // C. Full scale: a square wave at the corner and full-scale noise, at every setting, at the lowest and the
    // highest steps. Nothing may wrap; the output may only differ by the rounding and the held peaks.
    {
        int wraps = 0; double worst = 0, peak = 0;
        for (int high = 0; high < 2; ++high)
            for (int si = 0; si < 6; ++si)
                for (int slope = 0; slope < 4; ++slope)
                    for (int res = 0; res < (slope ? 4 : 1); ++res) {
                        int step = STEPS_TRIED[si];
                        long half = (long)std::lrint(RATE / hz(step) / 2);
                        Outcome sq = run(step, slope, res, high, 700, [&](long t) { return (t / half) & 1 ? -1.0 : 1.0; }, no_change);
                        Outcome nz = run(step, slope, res, high, 700, [&](long) { return noise(); }, no_change);
                        wraps += sq.wraps + nz.wraps;
                        worst = std::fmax(worst, std::fmax(sq.worst_diff, nz.worst_diff));
                        if (std::fmax(sq.worst_diff, nz.worst_diff) > 2e-3) std::printf("   C: %s %s dB/oct res %d at %.0f Hz: square %.5f, noise %.5f FS\n", high ? "hp" : "lp", SLOPE_NAME[slope], res, hz(STEPS_TRIED[si]), sq.worst_diff, nz.worst_diff);
                        peak = std::fmax(peak, std::fmax(sq.peak, nz.peak));
                    }
        verdict("C. wraps with full-scale square and noise, every setting", wraps, 0, "frames");
        verdict("C. worst sample difference to the held reference", worst, 0.005, "FS");
    }

    double settled_most = 0;
    // D. Silence after sound: one second of full-scale noise, then two of silence. What is left at the end.
    {
        double worst = 0;
        for (int high = 0; high < 2; ++high)
            for (int si = 0; si < 6; ++si)
                for (int slope = 0; slope < 4; ++slope)
                    for (int res = 0; res < (slope ? 4 : 1); ++res) {
                        Runner f; f.high = high; eq_cut_clear(f.st); f.set(STEPS_TRIED[si], slope, res);
                        int x[64];
                        for (int b = 0; b < 2100; ++b) {
                            for (int i = 0; i < 64; ++i) x[i] = b < 700 ? to_q31(noise()) : 0;
                            f.block(x, 64);
                        }
                        settled_most = std::fmax(settled_most, f.settled);
                        double here = 0;
                        for (int i = 0; i < 64; ++i) here = std::fmax(here, std::fabs((double)x[i]));
                        if (here > 0) std::printf("   D: %s %s dB/oct res %d at %.0f Hz: %.0f LSB31 left\n", high ? "hp" : "lp", SLOPE_NAME[slope], res, hz(STEPS_TRIED[si]), here);
                        worst = std::fmax(worst, here);
                    }
        verdict("D. what is left 2 s after full-scale noise stops", worst, 0, "LSB31");
        std::printf("   (the largest state the silence rule cleared: %.1f dBFS)\n", settled_most > 0 ? 20 * std::log10(settled_most) : -999.0);
    }

    // E. The frequency jumping to a random step every block, as an LFO or a hand can do, at the extreme resonance
    // of each slope, with full-scale noise. No wrap, and the output stays bounded.
    {
        int wraps = 0; double peak = 0;
        uint32_t jr = 99;
        for (int high = 0; high < 2; ++high)
            for (int slope = 0; slope < 4; ++slope) {
                auto jump = [&](int, int& step, int&, int&) {
                    jr = jr * 1103515245u + 12345u;
                    step = (int)((jr >> 8) % 232u);
                    return true;
                };
                Outcome o = run(14, slope, 3, high, 3000, [&](long) { return noise(); }, jump);
                wraps += o.wraps; peak = std::fmax(peak, o.peak);
                Outcome s = run(14, slope, 3, high, 3000, [&](long t) { return (t / 300) & 1 ? -1.0 : 1.0; }, jump);
                wraps += s.wraps; peak = std::fmax(peak, s.peak);
            }
        verdict("E. wraps with the frequency jumping every block", wraps, 0, "frames");
        std::printf("   (peak output %.3f of full scale)\n", peak);
    }

    // F. The hardest case first, by name: 36 dB/oct, extreme, at 30 Hz (step 14), a full-scale sine at the corner.
    {
        for (int high = 0; high < 2; ++high) {
            double w = 2 * M_PI * hz(14) / RATE;
            Outcome o = run(14, 3, 3, high, 6000, [&](long t) { return std::sin(w * t); }, no_change);
            std::printf("F. %s-pass 36 dB/oct extreme at 30 Hz, full-scale sine at 30 Hz: out rms %.3f (ref %.3f), peak %.3f, %d wraps\n",
                        high ? "high" : "low", o.out_rms_fixed, o.out_rms_ref, o.peak, o.wraps);
            if (o.wraps) ++failures;
        }
    }

    // G. Changes of type, every 50 blocks, on a 220 Hz sine of half full scale, at 101 Hz (step 56): the largest
    // step from one frame to the next, with the fade, against the sine's own and against the same changes made by
    // starting the new filter from rest (what step 3 did).
    {
        const int order[] = { 4, 8, 0, 1, 5, 3, 7, 2, 6, 0, 4 };
        double w = 2 * M_PI * 220 / RATE, own = 0.5 * w;
        double most[2] = { 0, 0 };
        for (int faded = 0; faded < 2; ++faded) {
            static Eq e; eq_clear(e);
            int l[64], r[64]; long t = 0; double last = 0;
            for (int blk = 0; blk < 50 * 11; ++blk) {
                int type = order[blk / 50];
                u32 restart = !faded && blk % 50 == 0;
                for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.5 * std::sin(w * t));
                one_band(e, l, r, 56, type, 0, 24, restart || blk == 0);
                for (int i = 0; i < 64; ++i) {
                    double y = l[i] / FULL;
                    if (blk > 0 || i > 0) most[faded] = std::fmax(most[faded], std::fabs(y - last));
                    last = y;
                }
            }
        }
        std::printf("G. largest frame-to-frame step: the sine's own %.4f, restarting %.4f, faded %.4f\n", own, most[0], most[1]);
        verdict("G. faded changes of type: largest step over the sine's own", most[1] / own, 1.5, "x");
    }

    // H. The corner jumping between 30 Hz and 495 Hz every 50 blocks (a square LFO, or a quick turn), high-pass and
    // low-pass 36 dB/oct, flat and extreme, on a 220 Hz sine of half full scale: the largest step from frame to frame.
    {
        double w = 2 * M_PI * 220 / RATE, own = 0.5 * w, most_res[4] = { 0, 0, 0, 0 };
        double rmost = 0;
        for (int type : { 4, 8 })
            for (int res : { 0, 3 }) {
                double& most = most_res[res];
                static Eq e; eq_clear(e);
                int l[64], r[64]; long t = 0; double last = 0;
                for (int blk = 0; blk < 50 * 12; ++blk) {
                    int step = (blk / 50) & 1 ? 111 : 14;
                    for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.5 * std::sin(w * t));
                    one_band(e, l, r, step, type, res, 24, blk == 0);
                    for (int i = 0; i < 64; ++i) {
                        double y = l[i] / FULL;
                        if (blk >= 50) most = std::fmax(most, std::fabs(y - last));
                        last = y;
                    }
                }
            }
        // the resonance jumping between flat and extreme every 50 blocks, at 220 Hz itself (step 81), 36 dB/oct
        for (int type : { 4, 8 }) {
            static Eq e; eq_clear(e);
            int l[64], r[64]; long t = 0; double last = 0;
            for (int blk = 0; blk < 50 * 12; ++blk) {
                int res = (blk / 50) & 1 ? 3 : 0;
                for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.25 * std::sin(w * t));
                one_band(e, l, r, 81, type, res, 24, blk == 0);
                for (int i = 0; i < 64; ++i) {
                    double y = l[i] / FULL;
                    if (blk >= 50) rmost = std::fmax(rmost, std::fabs(y - last));
                    last = y;
                }
            }
        }
        std::printf("H. corner jumping 30 <-> 495 Hz: largest frame-to-frame step flat %.4f, extreme %.4f (the sine's own %.4f)\n", most_res[0], most_res[3], own);
        std::printf("H. resonance jumping flat <-> extreme at the sine: largest step %.4f (the sine's own %.4f, x7.7 at extreme %.4f)\n",
                    rmost, own / 2, own / 2 * 7.73);
        verdict("H. corner jumps, flat: largest step over the sine's own", most_res[0] / own, 1.5, "x");
        verdict("H. corner jumps, extreme: over the sine's own at the 7.7x peak", most_res[3] / (own * 7.73), 1.0, "x");
        verdict("H. resonance jumps: over the sine's own at the 7.7x peak", rmost / (own / 2 * 7.73), 1.0, "x");
    }

    // I. The kinds that are not cuts against the reference: bell, notch, band-pass, low and high shelf, at six steps,
    // the four Q presets and five gains, a sine of 0.15 of full scale at the corner times 1/4 to 4. And the reference
    // itself: a bell's and a shelf's gain where it should be.
    {
        double worst = 0, ref_off = 0, flat = 0;
        const int kinds[] = { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF, EQ_HSHELF };
        const double ratio[] = { 0.25, 0.5, 1, 2, 4 };
        int told = 0;
        for (int kind : kinds)
            for (int si = 0; si < 6; ++si)
                for (int q = 0; q < 4; ++q)
                    for (int gain : { 0, 12, 24, 36, 48 }) {
                        if ((kind == EQ_NOTCH || kind == EQ_BPASS) && gain != 24) continue;
                        int step = STEPS_TRIED[si];
                        EqSet set[4] = { { (u32)step, (u32)kind, (u32)q, (u32)gain }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
                        for (double rt : ratio) {
                            double f = hz(step) * rt;
                            if (f > 20000) continue;
                            double w = 2 * M_PI * f / RATE;
                            Outcome o = run_eq(set, 300, [&](long t) { return 0.15 * std::sin(w * t); }, nullptr);
                            double in_rms = o.in_rms;
                            if (gain == 24 && kind != EQ_NOTCH && kind != EQ_BPASS) flat = std::fmax(flat, std::fabs(o.out_rms_fixed / in_rms - 1));
                            if (rt == 1 && kind == EQ_BELL && f >= 80) ref_off = std::fmax(ref_off, std::fabs(20 * std::log10(o.out_rms_ref / in_rms) - (gain - 24) / 2.0));
                            if (o.out_rms_ref < in_rms * 1e-3) continue;
                            double db = 20 * std::log10(o.out_rms_fixed / o.out_rms_ref);
                            worst = std::fmax(worst, std::fabs(db));
                            if (std::fabs(db) > 0.05 && told++ < 25)
                                std::printf("   I: kind %d q %d gain %d at %.0f Hz, sine at %.0f Hz: %+.3f dB\n", kind, q, gain, hz(step), f, db);
                        }
                    }
        verdict("I. bell/notch/band-pass/shelves against reference", worst, 0.05, "dB");
        verdict("I. the reference bell's gain at its centre against its dB (80 Hz up)", ref_off, 0.05, "dB");
        verdict("I. at 0 dB, bell and shelves pass the sine as it came", flat, 1e-5, "rel");
    }

    // J. All four bands together, full scale: 400 settings of every band drawn at random from what it offers
    // (extremes twice as likely), and the worst I can think of: everything boosted by 12 dB at 495 Hz at the
    // narrowest Q, with full-scale noise and a square. No wrap, and only the rounding against the held reference.
    {
        int wraps = 0, most_sections = 0; double worst = 0;
        uint32_t jr = 7;
        auto pick = [&](int n) { jr = jr * 1103515245u + 12345u; return (int)((jr >> 8) % (uint32_t)n); };
        for (int trial = 0; trial < 402; ++trial) {
            EqSet set[4];
            for (int i = 0; i < 4; ++i) {
                int kind = OFFERS[i][pick(OFFERED[i])];
                int step = pick(3) == 0 ? (pick(2) ? LEAST[i] : MOST[i]) : LEAST[i] + pick(MOST[i] - LEAST[i] + 1);
                int gain = pick(3) == 0 ? (pick(2) ? 0 : 48) : pick(49);
                set[i] = { (u32)step, (u32)kind, (u32)(pick(3) == 0 ? 3 : pick(4)), (u32)gain };
                if (pick(10) == 0) set[i].kind = EQ_OFF;
            }
            if (trial >= 400) {                          // the two by hand
                set[0] = { 111, EQ_LSHELF, 3, 48 }; set[1] = { 111, EQ_BELL, 3, 48 }; set[2] = { 111, EQ_BELL, 3, 48 };
                set[3] = { 159, EQ_HSHELF, 3, 48 };
                if (trial == 401) { set[0] = { 111, EQ_HP36, 3, 48 }; set[3] = { 159, EQ_LP36, 3, 48 }; }
            }
            long half = 1 + pick(400);
            Outcome nz = run_eq(set, 200, [&](long) { return noise(); }, &most_sections);
            Outcome sq = run_eq(set, 200, [&](long t) { return (t / half) & 1 ? -1.0 : 1.0; }, &most_sections);
            wraps += nz.wraps + sq.wraps;
            double d = std::fmax(nz.worst_diff, sq.worst_diff);
            if (d > 0.005) std::printf("   J: trial %d: %.4f FS (bands %u/%u/%u/%u kinds %u %u %u %u)\n", trial, d,
                                       set[0].step, set[1].step, set[2].step, set[3].step, set[0].kind, set[1].kind, set[2].kind, set[3].kind);
            worst = std::fmax(worst, d);
        }
        verdict("J. four bands at random settings, full scale: wraps", wraps, 0, "frames");
        verdict("J. worst sample difference to the held reference", worst, 0.005, "FS");
        std::printf("   (most sections in a block: %d)\n", most_sections);
    }

    // K. Every band's kind changed in the same block, on a sine of 0.3 of full scale at 220 Hz: one band fades at a
    // time, all four reach their new kinds within 4 fades, and no frame steps more than at a fade of one band.
    {
        static Eq e; eq_clear(e);
        EqSet a[4] = { { 56, EQ_HP24, 3, 24 }, { 81, EQ_BELL, 1, 36 }, { 120, EQ_BELL, 1, 12 }, { 207, EQ_LP36, 3, 24 } };
        EqSet b[4] = { { 56, EQ_HP36, 3, 24 }, { 81, EQ_NOTCH, 1, 36 }, { 120, EQ_BPASS, 1, 12 }, { 207, EQ_HSHELF, 3, 40 } };
        double w = 2 * M_PI * 220 / RATE, own = 0.3 * w, most = 0, last = 0;
        int l[64], r[64]; long t = 0; int fading_most = 0, most_sections = 0, done_at = -1;
        for (int blk = 0; blk < 400; ++blk) {
            const EqSet* set = (blk / 100) & 1 ? b : a;
            for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.3 * std::sin(w * t));
            eq_block(e, l, r, 64, set, blk == 0);
            int fading = 0; bool all = true;
            for (int i = 0; i < 4; ++i) { fading += e.band[i].fade < (u32)EQ_FADE_BLOCKS; all = all && e.band[i].type == set[i].kind; }
            fading_most = std::max(fading_most, fading);
            most_sections = std::max(most_sections, (int)e.ran);
            if (blk >= 100 && blk < 200 && all && fading == 0 && done_at < 0) done_at = blk - 100;
            for (int i = 0; i < 64; ++i) {
                double y = l[i] / FULL;
                if (blk > 20) most = std::fmax(most, std::fabs(y - last));
                last = y;
            }
        }
        std::printf("K. four kinds changed at once: done after %d blocks, most bands fading at once %d, most sections %d, largest step %.4f (the sine's own %.4f)\n",
                    done_at, fading_most, most_sections, most, own);
        verdict("K. bands fading at once", fading_most, 1, "bands");
        verdict("K. blocks until all four have their new kind", done_at < 0 ? 999 : done_at, 4 * EQ_FADE_BLOCKS + 4, "blocks");
        verdict("K. largest step over the sine's own at the boost (x2)", most / (own * 2), 1.5, "x");
    }

    // L. A bell's gain jumping from -12 to +12 dB and back every 50 blocks, at the sine's own 220 Hz (step 81), Q 4:
    // the largest frame step against the sine's own at +12 dB.
    {
        static Eq e; eq_clear(e);
        double w = 2 * M_PI * 220 / RATE, own = 0.2 * w * gain_a(48) * gain_a(48), most = 0, last = 0;
        int l[64], r[64]; long t = 0;
        for (int blk = 0; blk < 600; ++blk) {
            int gain = (blk / 50) & 1 ? 48 : 0;
            for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.2 * std::sin(w * t));
            one_band(e, l, r, 81, EQ_BELL, 3, gain, blk == 0);
            for (int i = 0; i < 64; ++i) {
                double y = l[i] / FULL;
                if (blk >= 50) most = std::fmax(most, std::fabs(y - last));
                last = y;
            }
        }
        std::printf("L. gain jumping -12 <-> +12 dB: largest step %.4f (the sine's own at +12 dB %.4f)\n", most, own);
        verdict("L. gain jumps: largest step over the sine's own at +12 dB", most / own, 1.2, "x");
        for (int kind : { EQ_BELL, EQ_LSHELF, EQ_HSHELF }) {
            eq_clear(e); most = 0; t = 0;
            for (int blk = 0; blk < 600; ++blk) {
                int q = (blk / 50) & 1 ? 3 : 0;
                for (int i = 0; i < 64; ++i, ++t) l[i] = r[i] = to_q31(0.2 * std::sin(w * t));
                one_band(e, l, r, 81, kind, q, 48, blk == 0);
                for (int i = 0; i < 64; ++i) {
                    double y = l[i] / FULL;
                    if (blk >= 50) most = std::fmax(most, std::fabs(y - last));
                    last = y;
                }
            }
            std::printf("L. kind %d at +12 dB, Q jumping between the first and the last preset: largest step %.4f\n", kind, most);
            verdict("L. Q jumps at +12 dB: largest step over the sine's own at +12 dB", most / own, 1.2, "x");
        }
    }

    // M. A bell's gain gliding down to 0 dB, where the band stops running, and up again, every 100 blocks, on a sine at
    // its centre: no step larger than the sine's own at +12 dB, and at 0 dB the sound as it came.
    {
        static Eq e; eq_clear(e);
        double w = 2 * M_PI * 220 / RATE, own = 0.2 * w * gain_a(48) * gain_a(48), most = 0, last = 0, off = 0;
        int l[64], r[64]; long t = 0;
        for (int blk = 0; blk < 800; ++blk) {
            int gain = (blk / 100) & 1 ? 24 : 48;
            int in[64];
            for (int i = 0; i < 64; ++i, ++t) in[i] = l[i] = r[i] = to_q31(0.2 * std::sin(w * t));
            one_band(e, l, r, 81, EQ_BELL, 3, gain, blk == 0);
            for (int i = 0; i < 64; ++i) {
                double y = l[i] / FULL;
                if (blk >= 50) most = std::fmax(most, std::fabs(y - last));
                if (e.band[0].idle) off = std::fmax(off, std::fabs((double)(l[i] - in[i])));
                last = y;
            }
        }
        std::printf("M. bell +12 <-> 0 dB, stopping at 0 dB: largest step %.4f (the sine's own at +12 dB %.4f)\n", most, own);
        verdict("M. to 0 dB and back: largest step over the sine's own at +12 dB", most / own, 1.2, "x");
        verdict("M. at 0 dB, stopped: the sound as it came", off, 0, "LSB31");
    }

    // N. The metering against the reference. One band alone, each kind each band offers (bells and shelves at -12 and +12 dB),
    // on a sine of a quarter of full scale at its corner (a band-pass: an octave above it): the band's level (e.peak) is the reference's most |out - in| at the
    // frames metered, within 1e-5 of full scale plus 0.1 percent. Two neighbouring bands on one frequency, each its own change
    // taken after the hold before it. The level follows the sound's: twice the sine, twice the level (D-07).
    {
        double worst = 0, fewest = 1e9; int cases = 0, small = 0;
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < OFFERED[b]; ++k) {
                int kind = OFFERS[b][k];
                bool gains = kind == EQ_BELL || kind == EQ_LSHELF || kind == EQ_HSHELF;
                for (int gi = 0; gi < (gains ? 2 : 1); ++gi) {
                    EqSet s[4] = { band_off(), band_off(), band_off(), band_off() };
                    s[b].step = (u32)((LEAST[b] + MOST[b]) / 2);
                    s[b].kind = (u32)kind; s[b].q = 1; s[b].gain = gains ? (gi ? 48u : 0u) : 24u;
                    double w = 2 * M_PI * hz((int)s[b].step) * (kind == EQ_BPASS ? 2 : 1) / RATE, top[4], ref_top[4];   // a band-pass passes its own corner whole: an octave above
                    worst = std::fmax(worst, meter_check(s, 160, [&](long t) { return 0.25 * std::sin(w * t); }, top, ref_top));
                    fewest = std::fmin(fewest, ref_top[b]);
                    ++cases; if (ref_top[b] < 1e-3) ++small;
                }
            }
        std::printf("N. %d kinds and gains, one band alone; the smallest reference level %.4f of full scale\n", cases, fewest);
        verdict("N. every kind, e.peak against the reference", worst, 1e-5, "FS");
        verdict("N. kinds whose reference level was too small to mean much", small, 0, "kinds");
        double w = 2 * M_PI * hz(100) / RATE;
        for (double amp : { 0.25, 0.6 }) {                // 0.6: the first bell's +12 dB goes over twice full scale, the hold cuts it
            EqSet s[4] = { band_off(), { 100, EQ_BELL, 1, 48 }, { 100, EQ_BELL, 1, 48 }, band_off() };
            double top[4], ref_top[4];
            double d = meter_check(s, 160, [&](long t) { return amp * std::sin(w * t); }, top, ref_top);
            std::printf("N. two bells +12 dB on step 100, a sine of %.2f: levels %.4f and %.4f of full scale (reference %.4f and %.4f)\n",
                        amp, top[1], top[2], ref_top[1], ref_top[2]);
            verdict(amp < 0.5 ? "N. neighbours on one frequency, each its own change" : "N. neighbours, the first held at twice full scale", d, 1e-5, "FS");
            verdict("N. neighbours: both bands have a change to read", std::fmin(top[1], top[2]) > 0.01 ? 0 : 1, 0, "bad");
        }
        EqSet s[4] = { band_off(), { 100, EQ_BELL, 1, 48 }, band_off(), band_off() };
        double lo[4], hi[4];
        meter_check(s, 200, [&](long t) { return 0.25 * std::sin(w * t); }, lo);
        meter_check(s, 200, [&](long t) { return 0.5 * std::sin(w * t); }, hi);
        std::printf("N. +12 dB bell, a sine of 0.25 and of 0.5: levels %.4f and %.4f\n", lo[1], hi[1]);
        verdict("N. twice the sound reads twice the level (no compensation)", std::fabs(hi[1] / lo[1] / 2 - 1), 0.01, "rel");
    }

    // O. What reads 0: an idle bell and shelf (0 dB), a band switched off, a silent block through a +12 dB bell (fresh, and
    // after sound and a long silence), all four bands off, a block of 32 frames. eq_meter_hand with no destination writes nothing.
    {
        static Eq e; int bad = 0;
        int l[64], r[64]; double w = 2 * M_PI * 220 / RATE;
        auto fill = [&](long t0) { for (int i = 0; i < 64; ++i) l[i] = r[i] = to_q31(0.25 * std::sin(w * (t0 + i))); };
        auto junk = [&]() { for (int i = 0; i < 4; ++i) e.peak[i] = 12345u; e.meter_cycles = 777u; };
        {   // idle shelf, idle bell, a bell that runs, a band off: the running one reads, the others 0
            EqSet s[4] = { { 62, EQ_LSHELF, 1, 24 }, { 100, EQ_BELL, 1, 24 }, { 100, EQ_BELL, 1, 48 }, band_off() };
            eq_clear(e);
            for (int b = 0; b < 40; ++b) { fill(64L * b); eq_block(e, l, r, 64, s, b == 0); }
            std::printf("O. idle shelf %u, idle bell %u, bell +12 dB %u, band off %u\n", e.peak[0], e.peak[1], e.peak[2], e.peak[3]);
            if (e.peak[0] || e.peak[1] || e.peak[3] || e.peak[2] == 0 || e.meter_cycles) ++bad;
        }
        {   // a silent block through a +12 dB bell, on a fresh start
            EqSet s[4] = { band_off(), band_off(), { 100, EQ_BELL, 1, 48 }, band_off() };
            eq_clear(e); junk();
            for (int i = 0; i < 64; ++i) l[i] = r[i] = 0;
            eq_block(e, l, r, 64, s, 1);
            if (e.peak[0] | e.peak[1] | e.peak[2] | e.peak[3]) ++bad;
        }
        {   // sound, then two seconds of silence: the states settle and the last block reads 0
            EqSet s[4] = { band_off(), band_off(), { 100, EQ_BELL, 1, 48 }, band_off() };
            eq_clear(e);
            for (int b = 0; b < 100; ++b) { fill(64L * b); eq_block(e, l, r, 64, s, b == 0); }
            u32 loud = e.peak[2];
            for (int b = 0; b < 700; ++b) { for (int i = 0; i < 64; ++i) l[i] = r[i] = 0; eq_block(e, l, r, 64, s, 0); }
            std::printf("O. a bell +12 dB: level %u in the sound, %u after two seconds of silence\n", loud, e.peak[2]);
            if (loud == 0 || e.peak[2]) ++bad;
        }
        {   // all four off: the early return reads 0 and its cycles 0
            EqSet s[4] = { band_off(), band_off(), band_off(), band_off() };
            eq_clear(e); junk(); fill(0);
            eq_block(e, l, r, 64, s, 1);
            if (e.peak[0] | e.peak[1] | e.peak[2] | e.peak[3] | e.meter_cycles) ++bad;
        }
        {   // a block of 32 frames: not metered, and the rotation stays where it was
            EqSet s[4] = { band_off(), { 100, EQ_BELL, 1, 48 }, band_off(), band_off() };
            eq_clear(e); fill(0);
            eq_block(e, l, r, 64, s, 1);
            u32 at = e.meter_at; junk(); fill(64);
            eq_block(e, l, r, 32, s, 0);
            if (e.peak[0] | e.peak[1] | e.peak[2] | e.peak[3] | e.meter_cycles || e.meter_at != at) ++bad;
        }
        {   // no destination: nothing is written, the window still turns over
            eq_clear(e); volatile u32 sentinel[4] = { 0xdeadbeefu, 0xdeadbeefu, 0xdeadbeefu, 0xdeadbeefu };
            u32 published = 0;
            for (int b = 0; b < 16; ++b) { junk(); published = eq_meter_hand(e, 0); }
            for (int i = 0; i < 4; ++i) if (sentinel[i] != 0xdeadbeefu || e.window[i]) ++bad;
            if (published != 1 || e.window_n) ++bad;
        }
        verdict("O. what is not metered, or is empty, reads 0", bad, 0, "cases");
    }

    // P. Tones the metering sees at a quarter and an eighth of the rate (the start rotating over the four phases), and four
    // +12 dB bands on full-scale noise (no wrap).
    {
        double w4 = 2 * M_PI * 11025.0 / RATE, w8 = 2 * M_PI * 5512.5 / RATE;
        for (int which = 0; which < 2; ++which) {
            static Eq e; eq_clear(e);
            EqSet s[4] = { band_off(), band_off(), { (u32)(which ? 195 : 219), EQ_BELL, 1, 48 }, band_off() };
            RefBand ref[4] = {};
            for (int i = 0; i < 4; ++i) refb_set(ref[i], (int)s[i].kind, (int)s[i].step, (int)s[i].q, (int)s[i].gain);
            volatile u32 out[4] = { 0, 0, 0, 0 };
            double w = which ? w8 : w4, full_rate = 0; long t = 0; int l[64], r[64];
            for (int b = 0; b < 400; ++b) {
                for (int i = 0; i < 64; ++i, ++t) {
                    l[i] = r[i] = to_q31(0.25 * std::sin(w * t));
                    double x = l[i] / FULL, y = refb_run(ref[2], x);
                    if (b >= 384) full_rate = std::fmax(full_rate, std::fabs(y - x));
                }
                eq_block(e, l, r, 64, s, b == 0);
                eq_meter_hand(e, out);
            }
            double got = out[2] / METER_FS;
            std::printf("P. %s Hz through a bell +12 dB at step %d: window %.4f of full scale, the full-rate peak %.4f\n",
                        which ? "5512.5" : "11025", (int)s[2].step, got, full_rate);
            verdict(which ? "P. fs/8: the share of the full-rate peak the window missed" : "P. fs/4: the share of the full-rate peak the window missed",
                    1 - got / full_rate, 0.5, "of it");
        }
        rng = 4242;
        EqSet s[4] = { { 62, EQ_LSHELF, 1, 48 }, { 135, EQ_BELL, 1, 48 }, { 150, EQ_BELL, 1, 48 }, { 195, EQ_HSHELF, 1, 48 } };
        double top[4], ref_top[4];
        double d = meter_check(s, 300, [&](long) { return noise(); }, top, ref_top);
        std::printf("P. four bands +12 dB on full-scale noise: levels of full scale %.3f %.3f %.3f %.3f (reference %.3f %.3f %.3f %.3f)\n",
                    top[0], top[1], top[2], top[3], ref_top[0], ref_top[1], ref_top[2], ref_top[3]);
        verdict("P. four bands +12 dB on noise: e.peak against the reference", d, 1e-5, "FS");
    }

    // Q. The sound is what version 8's was, and the state fits the 4096 bytes the recipe asks.
    {
        verdict("Q. sizeof(Eq), bytes (at most 4096)", (double)sizeof(Eq), 4096, "bytes");
        u32 sum = sound_sum();
        char what[160];
        std::snprintf(what, sizeof what, "Q. sizeof(Eq) %zu; output checksum %08x, version 8's %08x", sizeof(Eq), sum, EQ_V8_SUM);
        verdict(what, sum != EQ_V8_SUM, 0, "differ");
    }

    // R. The window: the most of 16 blocks, whatever their order, published on the 16th and cleared after; each Eq its own.
    {
        static Eq a, b2; int bad = 0;
        const u32 NONE = 0xdeadbeefu;
        u32 pk[16][4], most[4] = { 0, 0, 0, 0 };
        for (int t = 0; t < 16; ++t)
            for (int i = 0; i < 4; ++i) { pk[t][i] = (u32)(((t * 7 + i * 5) % 16) + 1) * 1000u + (u32)i; if (pk[t][i] > most[i]) most[i] = pk[t][i]; }
        for (int order = 0; order < 2; ++order) {
            eq_clear(a); volatile u32 out[4] = { NONE, NONE, NONE, NONE };
            for (int n = 0; n < 16; ++n) {
                int t = order ? 15 - n : n;
                for (int i = 0; i < 4; ++i) a.peak[i] = pk[t][i];
                u32 got = eq_meter_hand(a, out);
                if (n < 15 && (got != 0 || out[0] != NONE || out[3] != NONE)) ++bad;
                if (n == 15 && got != 1) ++bad;
            }
            for (int i = 0; i < 4; ++i) if (out[i] != most[i]) ++bad;
            for (int n = 0; n < 16; ++n) {                // a new window: smaller figures only, none of the old window's
                for (int i = 0; i < 4; ++i) a.peak[i] = n == 5 ? 40u + (u32)i : 3u;
                eq_meter_hand(a, out);
            }
            for (int i = 0; i < 4; ++i) if (out[i] != 40u + (u32)i) ++bad;
        }
        {   // two places, interleaved: B starts after 5 of A's blocks and publishes at its own 16th
            eq_clear(a); eq_clear(b2);
            volatile u32 oa[4] = { NONE, NONE, NONE, NONE }, ob[4] = { NONE, NONE, NONE, NONE };
            for (int s = 0; s < 21; ++s) {
                for (int i = 0; i < 4; ++i) a.peak[i] = 100u + (u32)s;
                u32 ga = s < 16 ? eq_meter_hand(a, oa) : 0;
                if ((s == 15) != (ga == 1)) ++bad;
                if (s >= 5) {
                    for (int i = 0; i < 4; ++i) b2.peak[i] = 5000u + (u32)s;
                    u32 gb = eq_meter_hand(b2, ob);
                    if ((s == 20) != (gb == 1)) ++bad;
                    if (s < 20 && ob[0] != NONE) ++bad;
                }
                if (s == 15 && (oa[0] != 115u || ob[0] != NONE)) ++bad;
            }
            if (ob[0] != 5020u || ob[3] != 5020u || oa[0] != 115u) ++bad;
        }
        {   // eq_clear empties a window
            eq_clear(a); volatile u32 out[4] = { NONE, NONE, NONE, NONE };
            for (int n = 0; n < 9; ++n) { for (int i = 0; i < 4; ++i) a.peak[i] = 9000u; eq_meter_hand(a, out); }
            eq_clear(a);
            if (a.window_n) ++bad;
            for (int n = 0; n < 16; ++n) { for (int i = 0; i < 4; ++i) a.peak[i] = 0; eq_meter_hand(a, out); }
            for (int i = 0; i < 4; ++i) if (out[i] != 0) ++bad;
        }
        verdict("R. the window: the most of 16, any order, own count a place", bad, 0, "faults");
    }

    // S. The fades, against version 9: with the knobs still, the sound and the levels of every fade are bit for bit version 9's,
    // and a fade start works out only what does not match: the filters trade places (eq_trade), so a kind that played the
    // block before is not worked out again. With the knobs moving and no fade, the sound is version 9's too.
    {
        FadeSum r = fade_sum();
        char what[160];
        std::snprintf(what, sizeof what, "S. fades, knobs still: output checksum %08x, version 9's %08x", r.sound, EQ_V9_FADE_SUM);
        verdict(what, r.sound != EQ_V9_FADE_SUM, 0, "differ");
        std::snprintf(what, sizeof what, "S. fades, knobs still: levels checksum %08x, version 9's %08x", r.levels, EQ_V9_FADE_LEVELS);
        verdict(what, r.levels != EQ_V9_FADE_LEVELS, 0, "differ");
        static const u32 FLIPS[5] = { 3, 0, 0, 0, 0 };
        u32 bad = 0;
        for (int k = 0; k < 5; ++k) bad += r.flips[k] != FLIPS[k];
        std::snprintf(what, sizeof what, "S. sections worked out at blue's flips %u %u %u %u %u (version 9: 5 each)",
                      r.flips[0], r.flips[1], r.flips[2], r.flips[3], r.flips[4]);
        verdict(what, bad, 0, "faults");
        verdict("S. sections worked out in part 1's other blocks after block 0", r.quiet, 0, "sections");
        std::snprintf(what, sizeof what, "S. parts 2 to 4: %u fade starts, each within its new kind's sections plus an idle band's old", r.starts);
        verdict(what, r.over + (r.starts != 42u), 0, "faults");
        u32 sum, most; double step;
        glide_run(false, false, 0, &sum, &step, &most);
        std::snprintf(what, sizeof what, "S. knobs moving, no fade: output checksum %08x, paced %08x (version 9's %08x)", sum, EQ_PACED_NOFADE_SUM, EQ_V9_NOFADE_SUM);
        verdict(what, sum != EQ_PACED_NOFADE_SUM, 0, "differ");
        std::snprintf(what, sizeof what, "S. knobs moving, no fade: most sections worked out in a block %u (room %d)", most, (int)EQ_WORK_MOST);
        verdict(what, most > (u32)EQ_WORK_MOST, 0, "over");
    }

    // T. Moving knobs with fades. The two filters of a band trade places at a fade start and nothing else changes, so with every
    // corner moving and blue's kind changing the sound is still version 9's bit for bit (the old kind's filter follows the
    // moving knobs through the fade, as in version 9; the hold of it was tried and not taken, CONTEXT.md "Smoothing").
    {
        char what[200];
        u32 sum, most;
        double step;
        glide_run(true, false, 0, &sum, &step, &most);
        std::snprintf(what, sizeof what, "T. glide_run noise, fades (knobs moving): checksum %08x, paced %08x (version 9's %08x)", sum, EQ_PACED_GLIDE_SUM, EQ_V9_GLIDE_SUM);
        verdict(what, sum != EQ_PACED_GLIDE_SUM, 0, "differ");
        std::printf("T. glide_run with fades: most sections worked out in a block %u (room %d; a new kind's filter is worked out at once)\n", most, (int)EQ_WORK_MOST);
    }

    // U. The sections a block filtered (Eq.ran), counted in eq_block before a fade's count moves on, so a fade's last block counts
    // both kinds. Part 1 of S.: blue's fades from block 66 and from block 140 run every block of their 16 with 10 sections (blue's
    // two kinds, the two bells, red's LP36), the block after with the new kind's alone (HP24 at 82 gives 8, HP36 at 156 gives 7);
    // version 9's count, taken after the block, read 8 in the last one. Every band idle at 0 dB, or off, filters none.
    {
        static Eq e;
        u32 keep = rng;
        rng = 12345;
        u32 bad = 0, ran[300];
        eq_clear(e);
        for (int b = 0; b < 300; ++b) {
            EqSet set[4];
            part1_set(b, true, false, set);
            int l[64], rr[64];
            for (int i = 0; i < 64; ++i) { l[i] = to_q31(0.5 * noise()); rr[i] = to_q31(0.5 * noise()); }
            eq_block(e, l, rr, 64, set, b == 0);
            ran[b] = e.ran;
        }
        for (int b = 66; b <= 81; ++b) bad += ran[b] != 10u;
        for (int b = 140; b <= 155; ++b) bad += ran[b] != 10u;
        bad += ran[82] != 8u;
        bad += ran[156] != 7u;
        char what[200];
        std::snprintf(what, sizeof what, "U. fades: blocks 66 to 81 and 140 to 155 filter 10 sections each (last blocks %u, %u); 82 gives %u, 156 gives %u",
                      ran[81], ran[155], ran[82], ran[156]);
        verdict(what, bad, 0, "faults");

        u32 idle_bad = 0, idle_most = 0;
        StepKinds s(24);
        eq_clear(e);
        for (int b = 0; b < 24; ++b) {
            EqSet set[4];
            s(b, set);
            int l[64], rr[64];
            for (int i = 0; i < 64; ++i) { l[i] = to_q31(0.5 * noise()); rr[i] = to_q31(0.5 * noise()); }
            eq_block(e, l, rr, 64, set, b == 0);
            idle_bad += e.ran != 0u;
            idle_most = std::max(idle_most, e.ran);
        }
        std::snprintf(what, sizeof what, "U. idle: blocks 0 to 23 of part 2, every band at 0 dB, filter at most %u sections", idle_most);
        verdict(what, idle_bad, 0, "faults");

        u32 off_bad = 0;
        EqSet off[4] = { { 56, EQ_OFF, 3, 24 }, { 111, EQ_OFF, 1, 24 }, { 159, EQ_OFF, 1, 24 }, { 207, EQ_OFF, 3, 24 } };
        eq_clear(e);
        for (int b = 0; b < 4; ++b) {
            int l[64], rr[64];
            for (int i = 0; i < 64; ++i) { l[i] = to_q31(0.5 * noise()); rr[i] = to_q31(0.5 * noise()); }
            eq_block(e, l, rr, 64, off, b == 0);
            off_bad += e.ran != 0u;
        }
        verdict("U. off: all four bands off, no section filtered", off_bad, 0, "faults");
        rng = keep;
    }

    // W. The quarter steps (version 11): eq_set_pos puts fine 0 to 3 a quarter of a step apart, the top step has none, and a
    // bell of +12 dB on ochre at step 100 and a quarter step k is loudest at its own corner, 20 x 2^((100 + k/4)/24) Hz: its
    // gain there within 0.1 dB of +12, and above what the bell of the step below gives there.
    {
        EqSet a = { 100, EQ_BELL, 1, 48 }; a.fine = 3;
        EqSet top = { (u32)EQ_STEPS - 1u, EQ_BELL, 1, 48 }; top.fine = 2;
        u32 pos_bad = (eq_set_pos(a) != 100u * 256u + 192u) + (eq_held(top).fine != 0u) + (eq_set_pos(eq_held(top)) != ((u32)EQ_STEPS - 1u) << 8);
        verdict("W. eq_set_pos: quarter steps, none above the top step", pos_bad, 0, "faults");
        double worst = 0, least_lead = 1e9;
        static Eq e;
        for (u32 k = 1; k < 4u; ++k) {
            double f = 20.0 * std::pow(2.0, (100.0 + k / 4.0) / 24.0), gain_db[2];
            for (int which = 0; which < 2; ++which) {
                EqSet s[4] = { { 0, EQ_OFF, 0, 24 }, { 100, EQ_BELL, 1, 48 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
                s[1].fine = which == 0 ? k : 0u;
                eq_clear(e);
                double in = 0, out = 0; long t = 0;
                for (int b = 0; b < 400; ++b) {
                    int l[64], rr[64];
                    for (int i = 0; i < 64; ++i, ++t) l[i] = rr[i] = to_q31(0.1 * std::sin(2 * M_PI * f * t / RATE));
                    double blk_in = 0;
                    for (int i = 0; i < 64; ++i) blk_in += (l[i] / FULL) * (l[i] / FULL);
                    eq_block(e, l, rr, 64, s, b == 0);
                    if (b >= 200) { in += blk_in; for (int i = 0; i < 64; ++i) out += (l[i] / FULL) * (l[i] / FULL); }
                }
                gain_db[which] = 10 * std::log10(out / in);
            }
            worst = std::fmax(worst, std::fabs(gain_db[0] - 12.0));
            least_lead = std::fmin(least_lead, gain_db[0] - gain_db[1]);
        }
        verdict("W. a bell at a quarter step: +12 dB at its own corner", worst, 0.1, "dB");
        verdict("W. ... and louder there than the step below's (least lead)", least_lead > 0 ? 0 : 1, 0, "faults");
    }

    std::printf("%d failure(s)\n", failures);
    return failures;
}
