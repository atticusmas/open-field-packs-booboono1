// The EQ's page, in whole numbers only: no floating point, no division, no library. The same source is compiled for the
// unit (eq.cpp) and, by tests_page.cpp, on a computer. Every plain function here is `static inline`: an unused plain
// static function fails the unit's -Werror build. Nothing newer than C++11.
//
// The page is layout N: a corner for each band. The page paints through a Sink, a type with
//   mask(x, y, w, h, cover, stride, colour)   a colour laid over a block of cover bytes (the base's op1f_paint_mask)
//   box(x, y, w, h, colour)                   a filled box (the base's op1f_paint_box)
// so the unit's sink calls the base and the computer's sink blends into a picture with the base's own rule.
#pragma once

#include "eq_filter.h"
#include "eq_glyphs.h"

// ---------------------------------------------------------------- colours (RGB565, the base's OP1F_COLOUR's formula)

#define EQ_COLOUR(r, g, b) ((((unsigned)(r) & 0xf8u) << 8) | (((unsigned)(g) & 0xfcu) << 3) | (((unsigned)(b) & 0xffu) >> 3))

static const unsigned EQ_NUMERAL_INK = EQ_COLOUR(0xec, 0xec, 0xe6);   // a numeral at rest
static const unsigned EQ_UNIT_INK = EQ_COLOUR(0x5a, 0x5a, 0x55);      // a unit, the ground line
static const unsigned EQ_DIM_INK = EQ_COLOUR(0x8a, 0x8a, 0x84);       // a numeral while another corner shows a readout
static const unsigned EQ_OFF_INK = EQ_COLOUR(0x37, 0x3d, 0x42);       // a band switched off
static const unsigned EQ_BAND_INK[4] = { EQ_COLOUR(0x7a, 0xa4, 0xcc), EQ_COLOUR(0xc9, 0xa2, 0x71),   // blue, ochre,
                                         EQ_COLOUR(0xb9, 0xbc, 0xaf), EQ_COLOUR(0xff, 0x5b, 0x3b) };  // grey, red

// ---------------------------------------------------------------- layout (board N on the 480 x 224 page)

// Left corners' ink starts at EQ_LEFT_X; right corners' ink ends at EQ_RIGHT_X (an exclusive edge: the last column is
// 457). The Y values are the top row's baselines; the bottom row's are EQ_ROW_STEP lower.
enum { EQ_LEFT_X = 22, EQ_RIGHT_X = 458, EQ_MIDDLE_X = 240, EQ_LABEL_Y = 34, EQ_NUMERAL_Y = 78, EQ_UNIT_Y = 94,
       EQ_ROW_STEP = 118 };

// Band 0 blue top left, 1 ochre bottom left, 2 grey top right, 3 red bottom right.
static inline u32 eq_corner_right(u32 band) { return band >= 2u; }
static inline u32 eq_corner_bottom(u32 band) { return band & 1u; }

// ---------------------------------------------------------------- text of the numbers

static inline u32 put_text(char* out, u32 at, const char* text) {
    while (*text) out[at++] = *text++;
    return at;
}

static inline u32 put_digits(char* out, u32 at, u32 n) {   // n from 0 to 99,999, no division
    static const u32 TENS[5] = { 10000, 1000, 100, 10, 1 };
    u32 started = 0;
    for (u32 i = 0; i < 5u; ++i) {
        u32 d = 0;
        while (n >= TENS[i]) { n -= TENS[i]; ++d; }
        if (d || started || i == 4u) { out[at++] = (char)('0' + d); started = 1; }
    }
    return at;
}

static inline u32 put_int(char* out, u32 at, int n) {
    if (n < 0) { out[at++] = '-'; n = -n; }
    return put_digits(out, at, (u32)n);
}

// 2^(k/24) for k = 0 to 23, in 65536ths.
static const u32 EQ_STEP_RATIO[24] = { 65536, 67456, 69433, 71468, 73562, 75717, 77936, 80220, 82570, 84990, 87480, 90043,
                                       92682, 95398, 98193, 101070, 104032, 107080, 110218, 113448, 116772, 120194, 123715, 127341 };

// The frequency of step s in whole Hz: 20 x 2^(s/24), rounded. Octaves by subtraction: no division.
static inline u32 eq_hz_of(u32 s) {
    u32 octave = 0;
    while (s >= 24u && octave < 10u) { s -= 24u; ++octave; }
    return (((20u * EQ_STEP_RATIO[s]) << octave) + 32768u) >> 16;
}

// The numeral of a frequency in whole Hz and its unit: below 1,000 Hz the hertz and "HZ"; from 1,000 Hz tenths of a
// kHz, rounded half up at 50 Hz, the digit and the dot left out when the tenth is 0, and "KHZ". The numeral holds only
// digits and a dot. The tenths and the kHz are counted by subtraction.
static inline const char* eq_hz_text(char* out, u32 hz, const char** unit) {
    u32 at = 0;
    if (hz < 1000u) {
        at = put_digits(out, 0, hz);
        *unit = "HZ";
    } else {
        u32 tenths = 0;
        hz += 50u;
        while (hz >= 100u) { hz -= 100u; ++tenths; }
        u32 whole = 0;
        while (tenths >= 10u) { tenths -= 10u; ++whole; }
        at = put_digits(out, 0, whole);
        if (tenths) {
            out[at++] = '.';
            out[at++] = (char)('0' + tenths);
        }
        *unit = "KHZ";
    }
    out[at] = 0;
    return out;
}

// ---------------------------------------------------------------- text from a face's glyphs

// The glyph of a character, 0 when the face lacks it.
static inline const EqGlyph* eq_glyph(const EqFace& f, char c) {
    unsigned char u = (unsigned char)c;
    if (u < 32u || u >= 128u) return 0;
    unsigned n = f.index[u - 32u];
    return n ? &f.glyph[n - 1u] : 0;
}

// The ink's left edge and (exclusive) right edge of a text, from the pen's start. 0 for a text without ink.
static inline int eq_ink_left(const EqFace& f, const char* t) {
    int pen = 0;
    for (; *t; ++t) {
        const EqGlyph* g = eq_glyph(f, *t);
        if (g && g->w) return pen + g->dx;
        pen += g ? (int)g->adv : (int)f.space;
    }
    return 0;
}

static inline int eq_ink_right(const EqFace& f, const char* t) {
    int pen = 0, right = 0;
    for (; *t; ++t) {
        const EqGlyph* g = eq_glyph(f, *t);
        if (g && g->w) right = pen + g->dx + (int)g->w;
        pen += g ? (int)g->adv : (int)f.space;
    }
    return right;
}

// A text, its pen starting at `pen` and its glyphs standing on `baseline`; each glyph with ink is one mask. A character
// the face lacks moves the pen by the face's space and paints nothing. Answers where the pen ended.
template <class S>
int eq_text(S& s, const EqFace& f, const char* t, int pen, int baseline, unsigned colour) {
    for (; *t; ++t) {
        const EqGlyph* g = eq_glyph(f, *t);
        if (!g) { pen += (int)f.space; continue; }
        if (g->w) s.mask(pen + (int)g->dx, baseline + (int)g->dy, (int)g->w, (int)g->h, EQ_COVER + g->at, (int)g->w, colour);
        pen += (int)g->adv;
    }
    return pen;
}

// A left text's ink starts at EQ_LEFT_X, a right text's ink ends at EQ_RIGHT_X.
template <class S>
int eq_text_at(S& s, const EqFace& f, const char* t, u32 right, int baseline, unsigned colour) {
    int pen = right ? (int)EQ_RIGHT_X - eq_ink_right(f, t) : (int)EQ_LEFT_X - eq_ink_left(f, t);
    return eq_text(s, f, t, pen, baseline, colour);
}

// ---------------------------------------------------------------- the page

// What a corner is painted from: the kind (an EQ_* number), the Q preset, the gain (0 to 48), whether the band is
// switched off, whether the base gave the heard value, that value in Hz (held to the band's range), and the readout
// being shown (0 none).
struct EqCornerIn { u32 kind, q, gain, off, heard, hz, readout; };
struct EqPageIn { u32 effect_off; EqCornerIn band[4]; };

template <class S>
void eq_paint_page(S& s, const EqPageIn& page) {
    for (u32 b = 0; b < 4u; ++b) {
        const EqCornerIn& c = page.band[b];
        char text[12];
        const char* unit = "";
        const char* shown = "-";
        if (c.heard) shown = eq_hz_text(text, c.hz, &unit);
        int baseline = (int)EQ_NUMERAL_Y + (eq_corner_bottom(b) ? (int)EQ_ROW_STEP : 0);
        eq_text_at(s, EQ_FACE_BIG, shown, eq_corner_right(b), baseline, EQ_NUMERAL_INK);
    }
}
