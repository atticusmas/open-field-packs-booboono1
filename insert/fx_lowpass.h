// The low-pass: 12 dB an octave, with resonance (Q 0.7 to 8). See gen_tables.py for the form. Inside, the sound is 18 dB
// down, which is room for the resonance; every sum is held at full scale, so it cannot wrap. The products are rounded:
// cut off, they would leave an offset that grows as the cutoff falls.
// state: 0 ic1, 1 ic2, 2 to 4 the coefficients as they glide, 5 not 0 once they are set.
#include "fx_lowpass_table.h"

static int lowpass_hz(int a) { return LP_HZ[a]; }

static void lowpass_run(i32* state, const i32* dry, i32* wet, int a, int b) {
    const i32* to = LP_TABLE[a][b];
    if (!state[5]) {
        state[5] = 1;
        state[2] = to[0]; state[3] = to[1]; state[4] = to[2];
    }
    i32 a1 = state[2], a2 = state[3], a3 = state[4], ic1 = state[0], ic2 = state[1];
    if (a1 == to[0] && a2 == to[1] && a3 == to[2]) {    // still
        for (int i = 0; i < SAMPLES; ++i) {
            i32 v3 = sub_s(dry[i] >> 3, ic2);
            i32 v1 = add_s(mult_r(a1, ic1), mult_r(a2, v3));
            i32 v2 = add_s(ic2, add_s(mult_r(a2, ic1), mult_r(a3, v3)));
            ic1 = add_s(v1, sub_s(v1, ic1));
            ic2 = add_s(v2, sub_s(v2, ic2));
            wet[i] = shl3_s(v2);
        }
    } else {                                            // a sixteenth of the way a block, a straight line within it
        i32 d1 = ((to[0] >> 4) - (a1 >> 4)) >> 6, d2 = ((to[1] >> 4) - (a2 >> 4)) >> 6, d3 = ((to[2] >> 4) - (a3 >> 4)) >> 6;
        for (int i = 0; i < SAMPLES; ++i) {
            a1 += d1; a2 += d2; a3 += d3;
            i32 v3 = sub_s(dry[i] >> 3, ic2);
            i32 v1 = add_s(mult_r(a1, ic1), mult_r(a2, v3));
            i32 v2 = add_s(ic2, add_s(mult_r(a2, ic1), mult_r(a3, v3)));
            ic1 = add_s(v1, sub_s(v1, ic1));
            ic2 = add_s(v2, sub_s(v2, ic2));
            wet[i] = shl3_s(v2);
        }
        if (d1 >= -1 && d1 <= 0 && d2 >= -1 && d2 <= 0 && d3 >= -1 && d3 <= 0) { a1 = to[0]; a2 = to[1]; a3 = to[2]; }   // there, to the last bits
        state[2] = a1; state[3] = a2; state[4] = a3;
    }
    state[0] = ic1;
    state[1] = ic2;
}
