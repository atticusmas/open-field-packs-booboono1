// The frequency knob's acceleration, on the display thread (the frame function), and nothing of the base: tests_page.cpp
// runs it on the Mac. Whole numbers only, no division, no 64-bit product.
//
// The frequency values are in quarter steps (EQ_FINE a step): 1/96 of an octave a value, 12.5 cents. A slow turn moves one
// value a detent, so the corner can be set finely; the faster the knob turns, the more values a detent moves, up to
// EQ_TURN_MOST (a third of an octave a detent at 32).
//
// The speed is a leaky count of the detents turned: each frame it loses about elapsed/100 of itself (EQ_TURN_LEAK_MS), and the
// frame's detents are added; a steady R detents a second reads about R/10 detents. A turn the other way starts it again from
// that turn alone, so a fast sweep that reverses is fine at once. Up to EQ_TURN_SLOW (1.5 detents: a steady turn of up to
// about 15 detents a second, whose speed peaks there just after each detent) every detent moves one value, so a lone detent
// from rest is always one; above it the values a detent grow with the square of the speed over it: at 24 detents a second a
// detent moves about 4 values, at 32 about 12, at 40 about 25, from about 45 the most. What is left of a value is kept (in
// 256ths), so a speed between two counts does not lose its share.
#pragma once

enum {
    EQ_FINE = 4,                       // values a step of eq_tables.h's 1/24 octave
    EQ_DETENT = 1024,                  // the base's turn for one detent of a knob
    EQ_TURN_LEAK_MS = 100,             // the speed's time, about
    EQ_TURN_SLOW = 1536,               // 1.5 detents of speed, in 1024ths: below it a detent is one value
    EQ_TURN_CURVE = 976,               // how fast it grows over that: (x/4)^2 x 976 / 2^16 in 256ths a value, x in 1024ths
    EQ_TURN_X_MOST = 5000,             // the speed over EQ_TURN_SLOW that is counted at most (the most is reached before it)
    EQ_TURN_MOST = 32,                 // values a detent at most
    EQ_TURN_SPEED_MOST = 64 * 1024     // a stalled frame cannot pile the speed up past this
};

// One band's knob, the frame function's alone. Zero is at rest.
struct EqTurn { u32 speed; int rest; u32 last_ms; int dir; };

static inline void eq_turn_clear(EqTurn& t) { t.speed = 0; t.rest = 0; t.last_ms = 0; t.dir = 0; }

// Values a detent, in 256ths, at a speed in 1024ths of a detent.
static inline u32 eq_turn_gain(u32 speed) {
    if (speed <= (u32)EQ_TURN_SLOW) return 256u;
    u32 x = speed - (u32)EQ_TURN_SLOW;
    if (x > (u32)EQ_TURN_X_MOST) x = (u32)EQ_TURN_X_MOST;
    x >>= 2;                                             // at most 1250: x^2 x 976 stays below 2^31
    u32 g = 256u + ((x * x * (u32)EQ_TURN_CURVE) >> 16);
    return g > (u32)EQ_TURN_MOST * 256u ? (u32)EQ_TURN_MOST * 256u : g;
}

// The frame's turn of one knob (`turn` in the base's 1024ths a detent, signed, since the last frame) at the frame's clock:
// the values the frequency moves, signed. A frame with no turn only lets the speed leak away.
static inline int eq_turn_step(EqTurn& t, int turn, u32 ms) {
    u32 dt = ms - t.last_ms;                             // the clock wraps harmlessly: a difference
    t.last_ms = ms;
    u32 keep = dt >= (u32)EQ_TURN_LEAK_MS ? 0u : 256u - ((dt * 655u) >> 8);   // 256 x (1 - dt/100), about
    t.speed = (t.speed >> 8) * keep + (((t.speed & 255u) * keep) >> 8);
    if (turn == 0) {
        if (t.speed == 0) t.rest = 0;                    // at rest again: nothing of the last turn is owed
        return 0;
    }
    int dir = turn > 0 ? 1 : -1;
    u32 size = (u32)(turn > 0 ? turn : -turn);
    if (dir != t.dir) { t.speed = 0; t.rest = 0; t.dir = dir; }   // the other way: fine again at once
    t.speed += size;
    if (t.speed > (u32)EQ_TURN_SPEED_MOST) t.speed = (u32)EQ_TURN_SPEED_MOST;
    u32 g = eq_turn_gain(t.speed);
    if (size > 64u * 1024u) size = 64u * 1024u;          // 64 detents in one frame at most: size x g stays below 2^31
    int moved = t.rest + (int)((size * g) >> 10) * dir;  // in 256ths of a value
    int whole = moved >= 0 ? moved >> 8 : -((-moved) >> 8);
    t.rest = moved - whole * 256;
    return whole;
}
