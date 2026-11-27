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

static int sections_of(const EqFilt& f) { return f.kind == EQ_OFF ? 0 : f.sections ? (int)f.sections : 1; }

// The sections the EQ ran in its last block, a fading band's old kind counted too.
static int sections_run(const Eq& e) {
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        const EqBand& b = e.band[i];
        bool fading = b.fade < (u32)EQ_FADE_BLOCKS;
        if (b.idle || (b.type == EQ_OFF && !fading)) continue;
        n += sections_of(b.c);
        if (fading) n += sections_of(b.o);
    }
    return n;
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
        if (most_sections) *most_sections = std::max(*most_sections, sections_run(e));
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
            most_sections = std::max(most_sections, sections_run(e));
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

    std::printf("%d failure(s)\n", failures);
    return failures;
}
