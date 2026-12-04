// What an effect of the slot is. To add one: write a header with a `run` and a line in the table of insert.cpp (EFFECTS).
//
// `run` works one channel of one block on the audio thread: 64 samples of `dry`, 32-bit fractions, into `wet`. It may
// use FX_STATE words of memory a channel, all 0 when the effect starts (and after the tape stood still). `a` and `b`
// are the two values as the owner set them, steps from 0 to most_a and most_b; a run glides them by itself where a jump
// is heard. It must not divide by a variable, use floats or 64-bit products, wait or log. The slot does the rest: the
// amount, the glides on and off, the mix, the page, the keeping with the tape.
#ifndef INSERT_FX_H
#define INSERT_FX_H

typedef int i32;
typedef unsigned u32;
enum { SAMPLES = 64, FX_STATE = 8 };

#ifdef OP1F_HOST
#include <stdint.h>
static inline i32 sat64(long long v) { return v > 0x7fffffffLL ? 0x7fffffff : v < -0x80000000LL ? (i32)0x80000000 : (i32)v; }
static inline i32 add_s(i32 a, i32 b) { return sat64((long long)a + b); }
static inline i32 sub_s(i32 a, i32 b) { return sat64((long long)a - b); }
static inline i32 mult_t(i32 a, i32 b) { return sat64(((long long)a * b) >> 31); }
static inline i32 mult_r(i32 a, i32 b) { return sat64(((long long)a * b + (1LL << 30)) >> 31); }
static inline i32 shl3_s(i32 a) { return sat64((long long)a * 8); }
#else
static inline i32 add_s(i32 a, i32 b) { i32 r; asm("%0 = %1 + %2 (S);" : "=d"(r) : "d"(a), "d"(b)); return r; }
static inline i32 sub_s(i32 a, i32 b) { i32 r; asm("%0 = %1 - %2 (S);" : "=d"(r) : "d"(a), "d"(b)); return r; }
static inline i32 mult_t(i32 a, i32 b) { i32 r; asm("%0 = %1 * %2 (T);" : "=d"(r) : "d"(a), "d"(b)); return r; }   // a fraction product
static inline i32 mult_r(i32 a, i32 b) { i32 r; asm("%0 = %1 * %2;" : "=d"(r) : "d"(a), "d"(b)); return r; }       // the same, rounded
static inline i32 shl3_s(i32 a) { i32 r; asm("%0 = %1 << 3 (S);" : "=d"(r) : "d"(a)); return r; }
#endif

struct Effect {
    const char* name;                                   // as the page says it
    const char* label_a;                                // the blue knob's word, and the second knob's; 0: the knob does nothing
    const char* label_b;
    int most_a, first_a;                                // the values' ends and where they start
    int most_b, first_b;
    int (*show_a)(int a);                               // the number the page shows for a value; 0: the value itself
    void (*run)(i32* state, const i32* dry, i32* wet, int a, int b);
    int stock;                                          // spike: the unit's own effect type it runs (0 delay .. 10 fazer), -1 none
};

#endif
