// The EQ's filter sections, in whole numbers only: no floating point, no 64-bit multiply, no division. The same
// source is compiled for the unit and, by tests.cpp, on a computer.
//
// The sound inside the EQ is the block's Q1.31 samples shifted right by EQ_HEAD bits, so full scale is 2^26 and a
// resonant peak or a boost has 32 times full scale of room before anything could wrap. Only the EQ's output is held
// at full scale (eq_out).
//
// A section is the trapezoidal state-variable filter (the form of Zavalishin and of Simper):
//   v3 = x - s2;  v1 = a1 s1 + a2 v3;  v2 = s2 + g v1;  s1 = 2 v1 - s1;  s2 = 2 v2 - s2
//   low-pass v2, band-pass v1, high-pass x - k v1 - v2
//   with g = tan(pi f / 44100), k = 1/Q, a1 = 1 / (1 + g (g + k)), a2 = g a1.
// (The usual v2 = s2 + a2 s1 + a3 v3, a3 = g a2, is the same as s2 + g v1, with one product less.)
// a1 s1 is worked out as s1 - b s1, b = 1 - a1: at a low corner a1 is 1 less a small number, which sets the
// resonance, and b keeps that number whole. A cut of 6 dB/oct is the one-pole of the same form:
//   v = G (x - s);  lp = v + s;  s = lp + v;  hp = x - lp,  with G = g / (1 + g).
//
// Each coefficient is 31 bits and a shift (EqCoef), so a small one keeps its 31 bits as well as a large one, and a
// product is the Blackfin's 32 x 32 fractional multiply, then the shift, rounded to nearest.
#pragma once

#include "eq_tables.h"

typedef unsigned int u32;

enum { EQ_HEAD = 5, EQ_FULL = 1 << (31 - EQ_HEAD) };

// ---------------------------------------------------------------- the two instructions a product is made of

// The product leaves out the low halves' product, below 2^-31 of a step of the answer: four instructions, not six.
#ifdef __bfin__
static inline int eq_frmul(int a, int b) {
    int r;
    asm("A1 = %1.H * %2.L (M), A0 = %1.H * %2.H;\n\tA1 += %2.H * %1.L (M);\n\tA1 = A1 >>> 15;\n\t%0 = (A0 += A1);"
        : "=d"(r) : "d"(a), "d"(b) : "A0", "A1");
    return r;
}
static inline int eq_shl(int v, int by) { return __builtin_bfin_shl_fr1x32(v, (short)by); }
static inline int eq_lead(unsigned v) { return v & 0x80000000u ? 0 : __builtin_bfin_norm_fr1x32((int)v) + 1; }   // v not 0
#else
// The same on a computer, step by step as the Blackfin's instructions do it (tests.cpp only).
static inline int eq_lead(unsigned v) { return __builtin_clz(v); }
static inline int eq_frmul(int a, int b) {
    long long aL = a & 0xffff, bL = b & 0xffff, aH = a >> 16, bH = b >> 16;
    long long a1 = 0;
    a1 += aH * bL + bH * aL;
    a1 >>= 15;
    long long r = aH * bH * 2 + a1;
    return r > 0x7fffffffLL ? 0x7fffffff : r < -0x80000000LL ? (int)0x80000000u : (int)r;
}
static inline int eq_shl(int v, int by) {
    if (by < 0) return v >> -by;
    long long r = (long long)v << by;
    return r > 0x7fffffffLL ? 0x7fffffff : r < -0x80000000LL ? (int)0x80000000u : (int)r;
}
#endif

// ---------------------------------------------------------------- working out coefficients, once a block

// (a x b) >> 32 of two unsigned words, exactly, from 16-bit pieces.
static inline u32 eq_mulhi(u32 a, u32 b) {
    u32 ah = a >> 16, al = a & 0xffffu, bh = b >> 16, bl = b & 0xffffu;
    u32 t = al * bl;
    u32 m1 = ah * bl + (t >> 16);
    u32 m2 = al * bh + (m1 & 0xffffu);
    return ah * bh + (m1 >> 16) + (m2 >> 16);
}

// A positive number of any size: m x 2^-s, m from 2^31 to 2^32 (or 0). Products of these keep 31 bits.
struct EqWide { u32 m; int s; };

static inline EqWide eq_wide(u32 v, int s) {
    EqWide w = { v, s };
    if (v == 0) return w;
    int z = eq_lead(v);                                  // the leading zeros, in one instruction on the Blackfin
    w.m = v << z;
    w.s += z;
    return w;
}

static inline EqWide eq_wmul(EqWide a, EqWide b) {
    EqWide w = { eq_mulhi(a.m, b.m), a.s + b.s - 32 };   // a x b = (p x 2^32) x 2^-(a.s + b.s)
    if (w.m == 0) return w;
    if (w.m < 0x80000000u) { w.m <<= 1; ++w.s; }
    return w;
}

// A coefficient: m x 2^-(31 + n), m from 2^30 to 2^31 - 1 (or 0); n from -2 (a value up to 4) up. r rounds the
// product's shift to nearest.
struct EqCoef { int m, n, r; };

static inline EqCoef eq_coef_of(EqWide w) {
    EqCoef k = { 0, 0, 0 };
    if (w.m == 0) return k;
    u32 m = (w.m >> 1) + (w.m & 1u);
    if (m > 0x7fffffffu) m = 0x7fffffffu;
    k.m = (int)m;
    k.n = w.s - 32;                                      // m x 2^-(s - 1) = m x 2^-(31 + (s - 32))
    k.r = k.n > 0 ? 1 << (k.n - 1) : 0;
    return k;
}

// x times a coefficient: x x m / 2^31, then shifted by n, rounded.
static inline int eq_mulc(int x, EqCoef k) { return eq_shl(eq_frmul(x, k.m) + k.r, -k.n); }

// 1 / y for y from 1 to below 32, y in 2^27ths: the answer in 2^31ths, held below 2^31. Three steps of Newton's from
// a table of 32 first guesses.
static inline u32 eq_recip(u32 y) {
    int n = 0;
    if (y < (1u << 28)) { y <<= 4; n += 4; }
    if (y < (1u << 30)) { y <<= 2; n += 2; }
    if (y < (1u << 31)) { y <<= 1; n += 1; }
    // y now in [2^31, 2^32): f = y / 2^32 in [0.5, 1); the y given was f x 2^(5 - n)
    u32 r = EQ_RECIP[(y >> 26) & 31u];                   // 1/f in 2^30ths
    for (int i = 0; i < 3; ++i) {
        u32 e = 0x80000000u - eq_mulhi(y, r);            // 2 - f r, in 2^30ths
        r = eq_mulhi(r, e) << 2;
    }
    // 1/y = (1/f) x 2^(n - 5): in 2^31ths that is r x 2^(n - 4), and n is at most 4 for y of 1 or more
    u32 a = r >> (4 - n);
    return a > 0x7fffffffu ? 0x7fffffffu : a;
}

// ---------------------------------------------------------------- one section

struct EqSvf { EqCoef b, a2, g, k; };                    // b = 1 - a1; k = 1/Q, for the high-pass
struct EqPole { EqCoef G; };

// g in 2^30ths (EQ_G), k = 1/Q in 2^29ths (EQ_CUT_K).
static inline EqSvf eq_svf(u32 g, u32 k) {
    u32 gk = (g >> 1) + k;                               // g + k, in 2^29ths
    u32 y = (1u << 27) + eq_mulhi(g, gk);                // 1 + t, t = g (g + k), in 2^27ths
    EqWide wg = eq_wide(g, 30), wa1 = eq_wide(eq_recip(y), 31);
    EqSvf f;
    f.b = eq_coef_of(eq_wmul(eq_wmul(wg, eq_wide(gk, 29)), wa1));   // t / (1 + t)
    f.a2 = eq_coef_of(eq_wmul(wg, wa1));                 // g / (1 + t), below 1/2
    f.g = eq_coef_of(wg);
    f.k = eq_coef_of(eq_wide(k, 29));
    return f;
}

static inline EqPole eq_pole(u32 g) {
    u32 a = eq_recip((1u << 27) + (g >> 3));             // 1 / (1 + g)
    EqPole p;
    p.G = eq_coef_of(eq_wmul(eq_wide(g, 30), eq_wide(a, 31)));
    return p;
}

enum { EQ_LOW = 0, EQ_HIGH = 1 };

// One side of one section over n frames, in place, with the side's states.
template <int PASS>
static void eq_svf_run(int* x, u32 n, const EqSvf& f, int& s1_, int& s2_) {
    int s1 = s1_, s2 = s2_;
    const EqCoef b = f.b, a2 = f.a2, g = f.g, k = f.k;
    for (u32 i = 0; i < n; ++i) {
        int v0 = x[i];
        int v3 = v0 - s2;
        int v1 = s1 - eq_mulc(s1, b) + eq_mulc(v3, a2);
        int v2 = s2 + eq_mulc(v1, g);
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        x[i] = PASS == EQ_LOW ? v2 : v0 - eq_mulc(v1, k) - v2;
    }
    s1_ = s1;
    s2_ = s2;
}

template <int PASS>
static void eq_pole_run(int* x, u32 n, const EqPole& p, int& s_) {
    int s = s_;
    const EqCoef G = p.G;
    for (u32 i = 0; i < n; ++i) {
        int v0 = x[i];
        int v = eq_mulc(v0 - s, G);
        int lp = v + s;
        s = lp + v;
        x[i] = PASS == EQ_LOW ? lp : v0 - lp;
    }
    s_ = s;
}

// ---------------------------------------------------------------- into the EQ and out of it

static inline void eq_in(int* x, u32 n) {
    for (u32 i = 0; i < n; ++i) x[i] >>= EQ_HEAD;
}

// eq_silent and eq_in in one pass: 1 when the block came in as exact silence.
static inline u32 eq_silent_in(int* x, u32 n) {
    int any = 0;
    for (u32 i = 0; i < n; ++i) {
        int v = x[i];
        any |= v;
        x[i] = v >> EQ_HEAD;
    }
    return any == 0;
}

// Back to Q1.31, held at full scale.
static inline void eq_out(int* x, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        int v = x[i];
        v = v > EQ_FULL - 1 ? EQ_FULL - 1 : v < -EQ_FULL ? -EQ_FULL : v;
        x[i] = (int)((u32)v << EQ_HEAD);
    }
}

// ---------------------------------------------------------------- the kinds of filter a band can be

// 0 off (the sound as it came); 1 to 4 high-pass 6/12/24/36 dB/oct; 5 to 8 low-pass 6/12/24/36; 9 low shelf;
// 10 high shelf; 11 bell; 12 notch; 13 band-pass.
enum { EQ_OFF = 0, EQ_HP6 = 1, EQ_HP12 = 2, EQ_HP24 = 3, EQ_HP36 = 4, EQ_LP6 = 5, EQ_LP12 = 6, EQ_LP24 = 7, EQ_LP36 = 8, EQ_LSHELF = 9, EQ_HSHELF = 10, EQ_BELL = 11,
       EQ_NOTCH = 12, EQ_BPASS = 13, EQ_KINDS = 14 };

static inline u32 eq_is_cut(u32 kind) { return kind - 1u < 8u; }

enum { EQ_SECTIONS = 3 };

// The output of a section that is not a cut, in the form of Simper's paper on the trapezoidal SVF:
//   y = m0 x + m1 v1 + m2 v2
// bell and notch x + m1 v1, band-pass m1 v1, low shelf x + m1 v1 + m2 v2, high shelf all three. With A = 10^(dB/40):
//   bell        g,      k = 1/(Q A),  m1 = k (A^2 - 1)
//   notch       g,      k = 1/Q,      m1 = -k
//   band-pass   g,      k = 1/Q,      m1 = k          (1 at the centre)
//   low shelf   g/vA,   k = 1/Q,      m1 = k (A - 1),        m2 = A^2 - 1
//   high shelf  g vA,   k = 1/Q,      m0 = A^2,  m1 = k (1 - A) A,  m2 = 1 - A^2
// Every m is below 4 in size at +-12 dB and the Q presets, as a coefficient must be.
struct EqMix { EqCoef m0, m1, m2; };

// A band's filter for one block: a cut of 1 to 3 sections or the pole, or one section with its mix.
struct EqFilt {
    u32 kind;
    u32 sections;                                        // cuts: 0 for 6 dB/oct (the pole), else 1 to 3
    EqPole pole;
    EqSvf svf[EQ_SECTIONS];
    EqMix mix;
};
typedef EqFilt EqCut;

struct EqCutState {
    int s1[EQ_SECTIONS][2], s2[EQ_SECTIONS][2];          // [section][side]; s1[0] is the pole's state too
};

// Positions between the table's entries, in 256ths: pos 256 x s is step s, and a glide (EqBand) moves through those
// between. g at a position: the two entries around it, in a straight line.
static inline u32 eq_g_at(u32 pos) {
    u32 s = pos >> 8, f = pos & 255u;
    if (s >= (u32)EQ_STEPS - 1u) return EQ_G[EQ_STEPS - 1];
    return EQ_G[s] + ((EQ_G[s + 1] - EQ_G[s]) >> 8) * f;
}

// 1/Q of a cut's section at a resonance between the four, in 256ths of one resonance to the next.
static inline u32 eq_k_at(u32 slope, u32 rpos, u32 section) {
    u32 r = rpos >> 8, f = rpos & 255u;
    if (r >= 3u) return EQ_CUT_K[slope - 1][3][section];
    u32 a = EQ_CUT_K[slope - 1][r][section], b = EQ_CUT_K[slope - 1][r + 1][section];
    return a - ((a - b) >> 8) * f;                       // the next resonance's k is never larger
}

// 1/Q between two Q presets (a table of four, falling), in 2^29ths.
static inline u32 eq_q_at(const unsigned* t, u32 rpos) {
    u32 r = rpos >> 8, f = rpos & 255u;
    if (r >= 3u) return t[3];
    return t[r] - ((t[r] - t[r + 1]) >> 8) * f;
}

// A gain table (EQ_GAIN_...) between two half dBs: gpos in 256ths of a gain step.
static inline int eq_gain_at(const int* t, u32 gpos) {
    u32 i = gpos >> 8, f = gpos & 255u;
    if (i >= (u32)EQ_GAINS - 1u) return t[EQ_GAINS - 1];
    return t[i] + ((t[i + 1] - t[i]) >> 8) * (int)f;
}

// u in any units times p, a positive factor below 2 in 2^28ths: in u's own units.
static inline u32 eq_scale(u32 u, int p) { return eq_mulhi(u, (u32)p << 3) << 1; }

// A signed coefficient v x 2^-s, and w x v x 2^-s.
static inline EqCoef eq_coef_signed(int v, int s) {
    EqCoef k = eq_coef_of(eq_wide(v < 0 ? (u32)-v : (u32)v, s));
    if (v < 0) k.m = -k.m;
    return k;
}

static inline EqCoef eq_coef_times(EqWide w, int v, int s) {
    EqCoef k = eq_coef_of(eq_wmul(w, eq_wide(v < 0 ? (u32)-v : (u32)v, s)));
    if (v < 0) k.m = -k.m;
    return k;
}

// slope 0 to 3 for 6, 12, 24, 36 dB/oct; pos and rpos as above. Its kind is left 0 (eq_filt_at sets it).
static inline EqCut eq_cut_at(u32 pos, u32 slope, u32 rpos) {
    EqCut c;
    c.kind = 0;
    u32 g = eq_g_at(pos);
    c.sections = slope == 0 ? 0 : slope == 1 ? 1 : slope == 2 ? 2 : 3;
    if (c.sections == 0) c.pole = eq_pole(g);
    for (u32 s = 0; s < c.sections; ++s) c.svf[s] = eq_svf(g, eq_k_at(slope, rpos, s));
    return c;
}

// The same at a step and a resonance of their own: step 0 to EQ_STEPS - 1, resonance 0 to 3.
static inline EqCut eq_cut(u32 step, u32 slope, u32 resonance) {
    if (step >= (u32)EQ_STEPS) step = EQ_STEPS - 1;
    return eq_cut_at(step << 8, slope, (resonance & 3u) << 8);
}

// Any kind at a corner, a Q (the resonance of a cut) and a gain, each as it glides, in 256ths.
static inline EqFilt eq_filt_at(u32 kind, u32 pos, u32 rpos, u32 gpos) {
    EqFilt f;
    if (eq_is_cut(kind)) {
        f = eq_cut_at(pos, (kind - 1u) & 3u, rpos);
        f.kind = kind;
        return f;
    }
    f.kind = kind;
    f.sections = kind == EQ_OFF ? 0u : 1u;
    if (kind == EQ_OFF) return f;
    const EqCoef zero = { 0, 0, 0 };
    f.mix.m0 = f.mix.m1 = f.mix.m2 = zero;
    u32 g = eq_g_at(pos);
    u32 kq = eq_q_at(kind == EQ_LSHELF || kind == EQ_HSHELF ? EQ_SHELF_K : EQ_BELL_K, rpos);
    EqWide wk = eq_wide(kq, 29);
    if (kind == EQ_BELL) {
        f.svf[0] = eq_svf(g, eq_scale(kq, eq_gain_at(EQ_GAIN_INVA, gpos)));
        f.mix.m1 = eq_coef_times(wk, eq_gain_at(EQ_GAIN_AMI, gpos), 28);
    } else if (kind == EQ_NOTCH || kind == EQ_BPASS) {
        f.svf[0] = eq_svf(g, kq);
        f.mix.m1 = eq_coef_of(wk);
        if (kind == EQ_NOTCH) f.mix.m1.m = -f.mix.m1.m;
    } else if (kind == EQ_LSHELF) {
        f.svf[0] = eq_svf(eq_scale(g, eq_gain_at(EQ_GAIN_ISQA, gpos)), kq);
        f.mix.m1 = eq_coef_times(wk, eq_gain_at(EQ_GAIN_AM1, gpos), 28);
        f.mix.m2 = eq_coef_signed(eq_gain_at(EQ_GAIN_A2M1, gpos), 28);
    } else {
        f.svf[0] = eq_svf(eq_scale(g, eq_gain_at(EQ_GAIN_SQA, gpos)), kq);
        f.mix.m0 = eq_coef_signed(eq_gain_at(EQ_GAIN_A2, gpos), 28);
        f.mix.m1 = eq_coef_times(wk, -eq_gain_at(EQ_GAIN_A2MA, gpos), 28);
        f.mix.m2 = eq_coef_signed(-eq_gain_at(EQ_GAIN_A2M1, gpos), 28);
    }
    return f;
}

static inline void eq_cut_clear(EqCutState& st) {
    for (u32 s = 0; s < (u32)EQ_SECTIONS; ++s) st.s1[s][0] = st.s1[s][1] = st.s2[s][0] = st.s2[s][1] = 0;
}

// Silence. Once the sound stops, the last changes of a low corner's states are below half a step and round away,
// so the states can stand still a little off 0: up to about -90 dBFS at 30 Hz. When a whole block came in as exact
// silence and every state of the side is below EQ_SETTLE (-84 dBFS), they are cleared, and silence goes out.
enum { EQ_SETTLE = 1 << 12 };

static inline u32 eq_silent(const int* x, u32 n) {
    int any = 0;
    for (u32 i = 0; i < n; ++i) any |= x[i];
    return any == 0;
}

static inline u32 eq_small(int v) { return (u32)(v + EQ_SETTLE) < (u32)(2 * EQ_SETTLE); }

static inline void eq_cut_settle(EqCutState& st, u32 side) {
    u32 small = 1;
    for (u32 s = 0; s < (u32)EQ_SECTIONS; ++s) small &= eq_small(st.s1[s][side]) & eq_small(st.s2[s][side]);
    if (!small) return;
    for (u32 s = 0; s < (u32)EQ_SECTIONS; ++s) st.s1[s][side] = st.s2[s][side] = 0;
}

template <int PASS>
static void eq_cut_run(int* x, u32 n, u32 side, const EqCut& c, EqCutState& st) {
    if (c.sections == 0) {
        eq_pole_run<PASS>(x, n, c.pole, st.s1[0][side]);
        return;
    }
    for (u32 s = 0; s < c.sections; ++s) eq_svf_run<PASS>(x, n, c.svf[s], st.s1[s][side], st.s2[s][side]);
}

// One section with its mix, over n frames, in place.
enum { EQ_MIX_PEAK = 0, EQ_MIX_BAND = 1, EQ_MIX_LOW = 2, EQ_MIX_HIGH = 3 };

template <int MIX>
static void eq_mix_run(int* x, u32 n, const EqSvf& f, const EqMix& m, int& s1_, int& s2_) {
    int s1 = s1_, s2 = s2_;
    const EqCoef b = f.b, a2 = f.a2, g = f.g, m0 = m.m0, m1 = m.m1, m2 = m.m2;
    for (u32 i = 0; i < n; ++i) {
        int v0 = x[i];
        int v3 = v0 - s2;
        int v1 = s1 - eq_mulc(s1, b) + eq_mulc(v3, a2);
        int v2 = s2 + eq_mulc(v1, g);
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        int y = eq_mulc(v1, m1);
        if (MIX == EQ_MIX_PEAK) y += v0;
        else if (MIX == EQ_MIX_LOW) y += v0 + eq_mulc(v2, m2);
        else if (MIX == EQ_MIX_HIGH) y += eq_mulc(v0, m0) + eq_mulc(v2, m2);
        x[i] = y;
    }
    s1_ = s1;
    s2_ = s2;
}

static inline void eq_filt_run(int* x, u32 n, u32 side, const EqFilt& f, EqCutState& st) {
    u32 kind = f.kind;
    if (kind == EQ_OFF) return;
    if (eq_is_cut(kind)) {
        if (kind >= (u32)EQ_LP6) eq_cut_run<EQ_LOW>(x, n, side, f, st);
        else eq_cut_run<EQ_HIGH>(x, n, side, f, st);
        return;
    }
    int& s1 = st.s1[0][side];
    int& s2 = st.s2[0][side];
    if (kind == EQ_BELL || kind == EQ_NOTCH) eq_mix_run<EQ_MIX_PEAK>(x, n, f.svf[0], f.mix, s1, s2);
    else if (kind == EQ_BPASS) eq_mix_run<EQ_MIX_BAND>(x, n, f.svf[0], f.mix, s1, s2);
    else if (kind == EQ_LSHELF) eq_mix_run<EQ_MIX_LOW>(x, n, f.svf[0], f.mix, s1, s2);
    else eq_mix_run<EQ_MIX_HIGH>(x, n, f.svf[0], f.mix, s1, s2);
}

// ---------------------------------------------------------------- four bands, in series

// The four bands run one after another inside the EQ's scale. Between two bands the sound is held at EQ_HOLD, twice
// full scale: a boost may go over full scale and a later band bring it back, but no band is handed more than its
// states have room for. Only the EQ's output is held at full scale.
//
// A band's kind changes with a fade: its filter for the old kind goes on beside the new one, from the states it had,
// while the sound fades from the old to the new in a straight line over EQ_FADE_BLOCKS blocks (16, 23 ms); the new
// filter starts from rest, and the fade hides both its start and the change. One band fades at a time: a band whose
// kind changes while another fades keeps its old kind until that fade is over, then fades in its turn. So at most one
// band runs twice. A change during the band's own fade starts a new fade from where the sound is then.
//
// At a fade start the band's two filters trade places (eq_trade), each with the key it was worked out for: the filter that
// played the block before becomes the old kind's, ready as it is, and the one that is now the new kind's is found ready
// too when that kind played a moment ago. So a flip to a kind and back works out no coefficients, where it had worked out
// both of the band's filters again at every flip.
//
// The corner, the Q and the gain glide: each block they move an eighth of the way to where they are set (at least a
// 256th of a step), so a jump of a knob or of an LFO comes out as a sweep of some 12 ms, not a step. The gain moves
// at most a quarter of its step a block besides (EQ_GAIN_GLIDE_MOST, 0.125 dB): an eighth of a jump of 24 dB would be
// 3 dB in one block, which clicks on a loud sound. So 24 dB take 0.28 s. The Q moves at most a 64th of the way from
// one preset to the next a block (EQ_Q_GLIDE_MOST): a bell boosted 12 dB clicks at a quicker change of its width. So
// one preset to the next takes 93 ms, the last back to the first 0.28 s. A change of Q or gain changes coefficients
// of a filter that goes on, and needs no fade.
enum { EQ_BANDS = 4, EQ_HOLD = 2 * EQ_FULL, EQ_FADE_BLOCKS = 16, EQ_FADE_SHIFT = 21, EQ_GLIDE_SHIFT = 3,
       EQ_GAIN_GLIDE_MOST = 64, EQ_Q_GLIDE_MOST = 4 };

// The metering (what a band changes, for the page's animals): of the 64 frames of a block, every fourth is looked at, 16
// a side, and the start of the four rotates from block to block, so a tone at a quarter or an eighth of the rate is not
// always seen at its zero crossings. A band's change is the most of |its output - its input| over those frames, left and
// right together, in the EQ's own units (full scale 2^26). The levels of 16 blocks (23.2 ms, longer than the display's
// 17.1 ms between frames) are gathered, and the most of them is what the frame function gets, as one word a band.
enum { EQ_METER_N = 16, EQ_METER_WINDOW = 16 };
static_assert((unsigned long long)EQ_FADE_BLOCKS * 64u << EQ_FADE_SHIFT == 1ull << 31, "the fade comes to 1 at its end");

// What a band is set to: its step (0 to EQ_STEPS - 1), its kind, its Q preset (0 to 3) and its gain (0 to 48); and fine, the
// quarter steps above the step (0 to 3: the knob's values are 1/96 of an octave). Left out, fine is 0.
struct EqSet { u32 step, kind, q, gain; u32 fine = 0; };

// A band's corner as a position in 256ths of a step (pos 256 x s is step s): its step and its quarter steps.
static inline u32 eq_set_pos(const EqSet& s) { return (s.step << 8) | ((s.fine & 3u) << 6); }

struct EqBand {
    EqCutState now, old;                                 // the states of the kind that plays, and of the one fading
    u32 type, old_type, fade;                            // fade: the blocks of the fade gone by, EQ_FADE_BLOCKS when none
    u32 pos, rpos, gpos;                                 // the corner, the Q and the gain as they glide, in 256ths
    EqFilt c, o;                                         // this block's filters of the two kinds: here, off the stack
    u32 c_at[4], o_at[4];                                // the kind, pos, rpos and gpos c and o were worked out for
    u32 idle;                                            // a bell or a shelf at 0 dB, not fading: it passes the sound
};

struct Eq {
    EqBand band[EQ_BANDS];
    u32 fader;                                           // the band that fades now, EQ_BANDS when none
    int was[64];                                         // the old kind's sound during a fade
    u32 peak[EQ_BANDS];                                  // this block's most |out - in| of each band (0 for a band that did not run)
    u32 meter_at;                                        // the blocks metered; its low two bits are the start offset
    u32 meter_cycles;                                    // what the metering took this block, in cycles (0 on a computer)
    u32 ran;                                             // the sections the last block filtered, a fading band's old kind counted too
    int ref[EQ_METER_N];                                 // a band's input at the frames metered
    u32 window[EQ_BANDS];                                // the most of each band's peaks over the window being gathered
    u32 window_n;                                        // the blocks of that window gone by
    u32 turn;                                            // the band whose filters are looked at first this block (eq_filt_paced)
};

static inline u32 eq_glide(u32 at, u32 to, int most) {
    int d = (int)to - (int)at;
    int m = d >> EQ_GLIDE_SHIFT;
    if (m == 0) m = d > 0 ? 1 : d < 0 ? -1 : 0;
    m = m > most ? most : m < -most ? -most : m;
    return (u32)((int)at + m);
}

// The sections a filter runs: the pole and a section with its mix count 1 each, and an off filter 0.
static inline u32 eq_sections_of(const EqFilt& f) { return f.kind == EQ_OFF ? 0u : f.sections ? f.sections : 1u; }

#ifndef __bfin__
static u32 eq_worked;                                    // on a computer only: the sections worked out so far, for the tests
#endif

// A filter worked out again only when what it stands on moved: a still knob costs nothing a block.
static inline void eq_filt_cached(EqFilt& f, u32* at, u32 kind, u32 pos, u32 rpos, u32 gpos) {
    if (at[0] == kind && at[1] == pos && at[2] == rpos && at[3] == gpos) return;
    f = eq_filt_at(kind, pos, rpos, gpos);
#ifndef __bfin__
    eq_worked += eq_sections_of(f);
#endif
    at[0] = kind;
    at[1] = pos;
    at[2] = rpos;
    at[3] = gpos;
}

// The sections a filter of a kind has, before it is worked out.
static inline u32 eq_sections_of_kind(u32 kind) {
    if (kind == EQ_OFF) return 0u;
    if (!eq_is_cut(kind)) return 1u;
    u32 slope = (kind - 1u) & 3u;
    return slope == 0u ? 1u : slope;
}

// Pacing: a filter whose kind is the one it was worked out for, only moved by a glide, is worked out again only while the
// block has room, EQ_WORK_MOST sections (the first one looked at always fits); else it keeps last block's coefficients and
// waits. A filter of a new kind, or never worked out, is worked out at once and uses up room too. 1 when it waited.
enum { EQ_WORK_MOST = 4 };

static inline u32 eq_filt_paced(EqFilt& f, u32* at, u32 kind, u32 pos, u32 rpos, u32 gpos, u32& room) {
    if (at[0] == kind && at[1] == pos && at[2] == rpos && at[3] == gpos) return 0;
    u32 cost = eq_sections_of_kind(kind);
    if (at[0] == kind && cost > room && room < (u32)EQ_WORK_MOST) return 1;
    eq_filt_cached(f, at, kind, pos, rpos, gpos);
    room = cost < room ? room - cost : 0u;
    return 0;
}

// The band's two filters change places, each with its key: at a fade start the kind that played becomes the old kind. They
// go word by word through one u32, never as a whole: an EqFilt temporary would put 200 bytes on eq_process's frame. An
// EqFilt holds only int and u32 members, which may alias each other.
static_assert(sizeof(EqFilt) % 4 == 0, "an EqFilt is a whole number of words");
static inline void eq_swap_words(u32* a, u32* b, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        u32 t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

static inline void eq_trade(EqBand& b) {
    eq_swap_words(reinterpret_cast<u32*>(&b.c), reinterpret_cast<u32*>(&b.o), (u32)(sizeof(EqFilt) / 4));
    eq_swap_words(b.c_at, b.o_at, 4);
}

static inline void eq_hold(int* x, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        int v = x[i];
        x[i] = v > EQ_HOLD - 1 ? EQ_HOLD - 1 : v < -EQ_HOLD ? -EQ_HOLD : v;
    }
}

static inline EqSet eq_held(EqSet s) {
    if (s.step >= (u32)EQ_STEPS - 1u) { s.step = EQ_STEPS - 1; s.fine = 0; }
    s.fine &= 3u;
    if (s.kind >= (u32)EQ_KINDS) s.kind = EQ_OFF;
    if (s.q > 3u) s.q = 3u;
    if (s.gain >= (u32)EQ_GAINS) s.gain = EQ_GAINS - 1;
    return s;
}

static inline void eq_clear(Eq& e) {
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
        EqBand& b = e.band[i];
        eq_cut_clear(b.now);
        eq_cut_clear(b.old);
        b.type = b.old_type = EQ_OFF;
        b.fade = EQ_FADE_BLOCKS;
        b.pos = b.rpos = 0;
        b.gpos = EQ_GAIN_ZERO << 8;
        b.c_at[0] = b.o_at[0] = EQ_KINDS;                // nothing worked out yet
        b.idle = 0;
    }
    e.fader = EQ_BANDS;
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i) e.peak[i] = e.window[i] = 0;
    e.meter_at = e.meter_cycles = e.window_n = e.ran = e.turn = 0;
    for (u32 i = 0; i < (u32)EQ_METER_N; ++i) e.ref[i] = 0;
}

// The frames looked at: every fourth, from `off` (0 to 3): frames off + 4 j, j from 0 to 15. eq_meter_take keeps a band's
// input there, eq_meter_peak answers the larger of `most` and the largest |x - kept| after the band has run. The difference
// stays far inside 32 bits (the sound is held at 2 FS between bands). Both are written out frame by frame, with no loop: in
// eq_process the compiler laid the loops out as branch loops of 6 and 10 instructions a frame metered (07-02-SUMMARY), and an
// unroll pragma is not honoured by the toolchain's GCC 8. The 16 frames, their stride and the magnitude are the loops' own.
static_assert(EQ_METER_N == 16, "eq_meter_take and eq_meter_peak are written out for 16 frames");

static inline u32 eq_peak_of(int x, int kept, u32 most) {
    int d = x - kept;
    u32 a = d < 0 ? (u32)-d : (u32)d;
    return a > most ? a : most;
}

static inline void eq_meter_take(const int* x, int* ref, u32 off) {
    const int* p = x + off;
    ref[0] = p[0];
    ref[1] = p[4];
    ref[2] = p[8];
    ref[3] = p[12];
    ref[4] = p[16];
    ref[5] = p[20];
    ref[6] = p[24];
    ref[7] = p[28];
    ref[8] = p[32];
    ref[9] = p[36];
    ref[10] = p[40];
    ref[11] = p[44];
    ref[12] = p[48];
    ref[13] = p[52];
    ref[14] = p[56];
    ref[15] = p[60];
}

static inline u32 eq_meter_peak(const int* x, const int* ref, u32 off, u32 most) {
    const int* p = x + off;
    most = eq_peak_of(p[0], ref[0], most);
    most = eq_peak_of(p[4], ref[1], most);
    most = eq_peak_of(p[8], ref[2], most);
    most = eq_peak_of(p[12], ref[3], most);
    most = eq_peak_of(p[16], ref[4], most);
    most = eq_peak_of(p[20], ref[5], most);
    most = eq_peak_of(p[24], ref[6], most);
    most = eq_peak_of(p[28], ref[7], most);
    most = eq_peak_of(p[32], ref[8], most);
    most = eq_peak_of(p[36], ref[9], most);
    most = eq_peak_of(p[40], ref[10], most);
    most = eq_peak_of(p[44], ref[11], most);
    most = eq_peak_of(p[48], ref[12], most);
    most = eq_peak_of(p[52], ref[13], most);
    most = eq_peak_of(p[56], ref[14], most);
    most = eq_peak_of(p[60], ref[15], most);
    return most;
}

// After a block: keep the larger of each band's window and peak; at the end of a window of EQ_METER_WINDOW blocks write
// the four to out[0] to out[3] (one word a band, when out is not 0), start the next window and answer 1; else 0.
static inline u32 eq_meter_hand(Eq& e, volatile u32* out) {
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i)
        if (e.peak[i] > e.window[i]) e.window[i] = e.peak[i];
    if (++e.window_n < (u32)EQ_METER_WINDOW) return 0;
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
        if (out) out[i] = e.window[i];
        e.window[i] = 0;
    }
    e.window_n = 0;
    return 1;
}

static void eq_band_run(EqBand& b, int* x, u32 n, u32 side, int* was) {
    if (b.fade < (u32)EQ_FADE_BLOCKS) {
        for (u32 i = 0; i < n; ++i) was[i] = x[i];
        eq_filt_run(was, n, side, b.o, b.old);
        eq_filt_run(x, n, side, b.c, b.now);
        u32 at = b.fade << 6;
        for (u32 i = 0; i < n; ++i) {
            int w = (int)((at + i) << EQ_FADE_SHIFT);    // 0 up to just under 1, in 2^31sts
            x[i] = was[i] + eq_frmul(x[i] - was[i], w);
        }
    } else {
        eq_filt_run(x, n, side, b.c, b.now);
    }
}

#ifdef __bfin__
static inline u32 eq_cycles() { u32 c; asm volatile("%0 = CYCLES;" : "=d"(c) : : "memory"); return c; }
#else
static inline u32 eq_cycles() { return 0; }
#endif

// One block of the four bands on both sides, in place: Q1.31 in, Q1.31 out. fresh: the EQ starts anew, with no fade.
// set_up, when not 0, gets the cycle counter once the filters are worked out: what the block's setting up took.
static void eq_block(Eq& e, int* left, int* right, u32 n, const EqSet* sets, u32 fresh, u32* set_up = 0) {
    if (n > 64u) n = 64u;
    EqSet set[EQ_BANDS];
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i) set[i] = eq_held(sets[i]);
    if (fresh) {
        eq_clear(e);
        for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
            EqBand& b = e.band[i];
            b.type = set[i].kind;
            b.pos = eq_set_pos(set[i]);
            b.rpos = set[i].q << 8;
            b.gpos = set[i].gain << 8;
        }
    } else {
        if (e.fader < (u32)EQ_BANDS && e.band[e.fader].fade >= (u32)EQ_FADE_BLOCKS) e.fader = EQ_BANDS;
        for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
            EqBand& b = e.band[i];
            if (set[i].kind == b.type || (e.fader != (u32)EQ_BANDS && e.fader != i)) continue;
            b.old = b.now;                               // a new fade, from the kind that plays now
            eq_trade(b);                                 // and its filter, ready, becomes the old kind's
            b.old_type = b.type;
            eq_cut_clear(b.now);
            b.type = set[i].kind;
            b.fade = 0;
            e.fader = i;
        }
    }
    for (u32 i = 0; i < (u32)EQ_BANDS; ++i) e.peak[i] = 0;   // a block that is not metered, or returns early, reads 0
    e.meter_cycles = 0;
    e.ran = 0;                                           // counted below, before a fade's count moves on: its last block counts both kinds
    u32 meter = n == 64u, off = e.meter_at & 3u;
    if (meter) ++e.meter_at;
    u32 any = 0, room = EQ_WORK_MOST, waited = EQ_BANDS;
    for (u32 j = 0; j < (u32)EQ_BANDS; ++j) {           // from e.turn round: a band that waited goes first next block
        u32 i = (e.turn + j) & (u32)(EQ_BANDS - 1);
        EqBand& b = e.band[i];
        b.pos = eq_glide(b.pos, eq_set_pos(set[i]), 1 << 30);
        b.rpos = eq_glide(b.rpos, set[i].q << 8, EQ_Q_GLIDE_MOST);
        b.gpos = eq_glide(b.gpos, set[i].gain << 8, EQ_GAIN_GLIDE_MOST);
        u32 fading = b.fade < (u32)EQ_FADE_BLOCKS;
        u32 gains = b.type == (u32)EQ_BELL || b.type == (u32)EQ_LSHELF || b.type == (u32)EQ_HSHELF;
        u32 idle = !fading && gains && b.gpos == (u32)EQ_GAIN_ZERO << 8;
        if (idle && !b.idle) eq_cut_clear(b.now);        // at 0 dB from now: started again from rest when it moves
        b.idle = idle;
        if ((b.type == (u32)EQ_OFF && !fading) || idle) continue;
        any = 1;
        u32 wait = eq_filt_paced(b.c, b.c_at, b.type, b.pos, b.rpos, b.gpos, room);
        if (fading) wait |= eq_filt_paced(b.o, b.o_at, b.old_type, b.pos, b.rpos, b.gpos, room);
        if (wait && waited == (u32)EQ_BANDS) waited = i;
        e.ran += eq_sections_of(b.c);
        if (fading) e.ran += eq_sections_of(b.o);
    }
    e.turn = waited < (u32)EQ_BANDS ? waited : (e.turn + 1u) & (u32)(EQ_BANDS - 1);
    if (set_up) *set_up = eq_cycles();
    if (!any) return;                                    // all off: the sound goes out bit for bit as it came
    for (u32 side = 0; side < 2u; ++side) {
        int* x = side ? right : left;
        u32 silent = eq_silent_in(x, n);
        u32 last = EQ_BANDS;
        for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
            EqBand& b = e.band[i];
            if ((b.type == (u32)EQ_OFF && b.fade >= (u32)EQ_FADE_BLOCKS) || b.idle) continue;
            if (last != (u32)EQ_BANDS) eq_hold(x, n);    // between two bands that run
            if (meter) {                                 // the sound is read, never written: its path is as it was
                u32 c = eq_cycles();
                eq_meter_take(x, e.ref, off);
                e.meter_cycles += eq_cycles() - c;
            }
            eq_band_run(b, x, n, side, e.was);
            if (meter) {
                u32 c = eq_cycles();
                e.peak[i] = eq_meter_peak(x, e.ref, off, e.peak[i]);
                e.meter_cycles += eq_cycles() - c;
            }
            last = i;
        }
        eq_out(x, n);
        if (silent)
            for (u32 i = 0; i < (u32)EQ_BANDS; ++i) {
                eq_cut_settle(e.band[i].now, side);
                eq_cut_settle(e.band[i].old, side);
            }
    }
    if (e.fader < (u32)EQ_BANDS) ++e.band[e.fader].fade;
}
