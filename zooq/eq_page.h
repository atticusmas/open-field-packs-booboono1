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
#include "eq_animals.h"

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

// 2^(k/96) for k = 0 to 3, in 65536ths: the quarter steps of the knob's values.
static const u32 EQ_FINE_RATIO[4] = { 65536, 66011, 66489, 66971 };

// The frequency of knob value v in whole Hz, v in quarter steps (4 a step): 20 x 2^(v/96), rounded. A whole step is eq_hz_of's.
// The quarter's ratio is 1 + r/65536 with r at most 1435, and 20 x 2^(s/24) in 65536ths is below 2^22, so its product with r
// stays below 2^32.
static inline u32 eq_hz_of_fine(u32 v) {
    u32 s = v >> 2, k = v & 3u;
    if (k == 0u) return eq_hz_of(s);
    u32 octave = 0;
    while (s >= 24u && octave < 10u) { s -= 24u; ++octave; }
    u32 base = 20u * EQ_STEP_RATIO[s];
    base += (base * (EQ_FINE_RATIO[k] - 65536u)) >> 16;
    return ((base << octave) + 32768u) >> 16;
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

// ---------------------------------------------------------------- gain, and what a readout is

// The kinds that have a gain: the bell and the two shelves. Of the others the gain is remembered and shown greyed, and
// shift + turn does not change it (D-13).
static inline u32 eq_has_gain(u32 kind) { return kind == (u32)EQ_BELL || kind == (u32)EQ_LSHELF || kind == (u32)EQ_HSHELF; }

// The gain (0 to EQ_GAINS - 1, EQ_GAIN_ZERO is 0 dB) after `steps` half-dB steps of shift + turn: held to its range for
// a kind with gain, unchanged for a kind without (D-13).
static inline u32 eq_gain_after(u32 kind, u32 gain, int steps) {
    if (!eq_has_gain(kind)) return gain;
    int g = (int)gain + steps;
    return g < 0 ? 0u : g > (int)EQ_GAINS - 1 ? (u32)EQ_GAINS - 1u : (u32)g;
}

// The numeral of a gain in half dB: a sign for a gain that is not 0, the whole dB, a dot and .0 or .5: "+6.0", "-12.0",
// "-0.5", and "0.0" for 0 dB. The unit (DB) is drawn apart. Whole numbers only, no division.
static inline const char* eq_gain_text(char* out, u32 gain) {
    int half = (int)gain - (int)EQ_GAIN_ZERO;
    u32 at = 0;
    if (half < 0) { out[at++] = '-'; half = -half; }
    else if (half > 0) out[at++] = '+';
    u32 whole = 0, a = (u32)half;
    while (a >= 2u) { a -= 2u; ++whole; }
    at = put_digits(out, at, whole);
    out[at++] = '.';
    out[at++] = a ? '5' : '0';
    out[at] = 0;
    return out;
}

// A readout: the value a gesture changes, shown in its corner for EQ_READOUT_MS after the last change (D-12). The frame
// function times it from the milliseconds the base gives it; the compare is by the signed difference, so a clock that
// wraps does no harm.
enum { EQ_READ_NONE = 0, EQ_READ_GAIN = 1, EQ_READ_Q = 2, EQ_READ_TYPE = 3, EQ_READOUT_MS = 1500 };

struct EqReadout { u32 what, until; };

static inline void eq_readout_set(EqReadout& r, u32 what, u32 ms) { r.what = what; r.until = ms + (u32)EQ_READOUT_MS; }
static inline void eq_readout_clear(EqReadout& r) { r.what = 0; }
static inline u32 eq_readout_live(const EqReadout& r, u32 ms) { return r.what != 0 && (int)(ms - r.until) < 0 ? r.what : 0u; }

// The Q of a kind as a text (D-10): bell, notch and band-pass 0.5, 1, 2, 4; the shelves 0.5, 0.7, 1, 1.4; a cut of 12, 24
// or 36 dB/oct a resonance name, which takes the numeral's place in the MID face; a cut of 6 dB/oct has no Q: N/A.
static const char EQ_BELL_QS[4][4] = { "0.5", "1", "2", "4" };
static const char EQ_SHELF_QS[4][4] = { "0.5", "0.7", "1", "1.4" };
static const char EQ_RESONANCES[4][8] = { "FLAT", "MILD", "STRONG", "EXTREME" };

static inline const char* eq_q_text(u32 kind, u32 q) {
    q &= 3u;
    if (eq_is_cut(kind)) return ((kind - 1u) & 3u) == 0u ? "N/A" : EQ_RESONANCES[q];
    if (kind == (u32)EQ_LSHELF || kind == (u32)EQ_HSHELF) return EQ_SHELF_QS[q];
    return EQ_BELL_QS[q];
}

// Which readout two or three gestures of one frame on one band show: the gain over the Q over the type. The arguments are
// the steps of shift + turn and of press + turn, and the clicks of the knob, since the last frame.
static inline u32 eq_readout_pick(int gain_steps, int kind_steps, u32 clicks) {
    return gain_steps != 0 ? (u32)EQ_READ_GAIN : clicks != 0u ? (u32)EQ_READ_Q : kind_steps != 0 ? (u32)EQ_READ_TYPE : (u32)EQ_READ_NONE;
}

// What a corner is painted from: the kind (an EQ_* number), the Q preset, the gain (0 to 48), whether the band is
// switched off, whether the base gave the heard value, that value in Hz (held to the band's range), and the readout
// being shown (0 none).
struct EqCornerIn { u32 kind, q, gain, off, heard, hz, readout; };
struct EqPageIn { u32 effect_off; EqCornerIn band[4]; };

// The type labels, by kind number (the EQ_* numbers of eq_filter.h; 0 is a band without a type).
static const char EQ_KIND_NAMES[EQ_KINDS][11] = { "", "HP 6", "HP 12", "HP 24", "HP 36", "LP 6", "LP 12", "LP 24", "LP 36",
                                                  "LOW SHELF", "HIGH SHELF", "BELL", "NOTCH", "BAND PASS" };

static inline const char* eq_kind_name(u32 kind) { return kind < (u32)EQ_KINDS ? EQ_KIND_NAMES[kind] : ""; }

// What one corner shows, worked out before it is painted: its type label, its numeral and its unit, each with its
// colour. label_lit is for the label's lit state (a readout is being shown); 0 at rest.
// numeral_word is 1 when the numeral is a word (a resonance name or N/A): it is painted with the MID face on the numeral's
// baseline, aligned like the numeral; 0 for digits, in the BIG face.
struct EqCorner {
    const char* label; unsigned label_ink; u32 label_lit;
    char numeral[8]; u32 numeral_word; unsigned numeral_ink;
    const char* unit; unsigned unit_ink;
};

// The corner of a band (D-04): the kind's name in the band's colour, the frequency numeral, its unit in grey, or, while
// the band's readout is shown, the readout. others_read is 1 while another corner shows a readout: the numeral is then
// dimmed. A band whose heard value is missing shows "-" and no unit. A band switched off by a hold, or any band while the
// whole effect is switched off, is drawn whole in the off colour with the unit OFF (D-14, D-15): its numeral still
// follows the heard value, and an off corner is never dimmed further by others_read. A readout wins over a band's off
// style (a default of ours); the effect switched off wins over a readout (D-15). A gain readout (D-09) is the signed gain
// and the unit DB in the band's colour, greyed when the kind has no gain (D-13). Filled field by field: no struct copy.
static inline void eq_corner(u32 band, const EqCornerIn& in, u32 others_read, u32 effect_off, EqCorner& out) {
    u32 shown = effect_off ? 0u : in.readout;
    u32 off = effect_off || (in.off && !shown);
    const char* unit = "";
    out.label = eq_kind_name(in.kind);
    out.label_ink = off ? EQ_OFF_INK : EQ_BAND_INK[band & 3u];
    out.label_lit = 0;
    out.numeral_word = 0;
    if (in.heard) {
        eq_hz_text(out.numeral, in.hz, &unit);
    } else {
        out.numeral[0] = '-';
        out.numeral[1] = 0;
    }
    out.numeral_ink = off ? EQ_OFF_INK : others_read ? EQ_DIM_INK : EQ_NUMERAL_INK;
    out.unit = off ? "OFF" : unit;
    out.unit_ink = off ? EQ_OFF_INK : EQ_UNIT_INK;
    if (shown == (u32)EQ_READ_GAIN) {
        eq_gain_text(out.numeral, in.gain);
        out.numeral_ink = eq_has_gain(in.kind) ? EQ_BAND_INK[band & 3u] : EQ_UNIT_INK;
        out.unit = "DB";
        out.unit_ink = out.numeral_ink;
    } else if (shown == (u32)EQ_READ_Q) {                // D-10: the Q, the unit Q, both in the band's colour
        const char* q = eq_q_text(in.kind, in.q);
        out.numeral[put_text(out.numeral, 0, q)] = 0;
        out.numeral_word = eq_is_cut(in.kind);           // a resonance name or N/A: the MID face
        out.numeral_ink = EQ_BAND_INK[band & 3u];
        out.unit = "Q";
        out.unit_ink = out.numeral_ink;
    } else if (shown == (u32)EQ_READ_TYPE) {             // D-11: the label lit, the numeral still the frequency
        out.label_ink = EQ_NUMERAL_INK;
        out.label_lit = 1;
        out.numeral_ink = EQ_NUMERAL_INK;
    }
}

// A corner: the label, the numeral and the unit, left corners' ink from EQ_LEFT_X, right corners' ink to EQ_RIGHT_X, on
// the top row's lines or EQ_ROW_STEP lower on the bottom row's.
template <class S>
void eq_paint_corner(S& s, u32 band, const EqCorner& c) {
    u32 right = eq_corner_right(band);
    int step = eq_corner_bottom(band) ? (int)EQ_ROW_STEP : 0;
    if (c.label[0]) {
        eq_text_at(s, EQ_FACE_LABEL, c.label, right, (int)EQ_LABEL_Y + step, c.label_ink);
        if (c.label_lit) {                               // D-11: the lit label's 1 px underline in the band's colour
            int left = right ? (int)EQ_RIGHT_X - eq_ink_right(EQ_FACE_LABEL, c.label) + eq_ink_left(EQ_FACE_LABEL, c.label)
                             : (int)EQ_LEFT_X;
            s.box(left, (int)EQ_LABEL_Y + step + 2, eq_ink_right(EQ_FACE_LABEL, c.label) - eq_ink_left(EQ_FACE_LABEL, c.label), 1,
                  EQ_BAND_INK[band & 3u]);
        }
    }
    eq_text_at(s, c.numeral_word ? EQ_FACE_MID : EQ_FACE_BIG, c.numeral, right, (int)EQ_NUMERAL_Y + step, c.numeral_ink);
    if (c.unit[0]) eq_text_at(s, EQ_FACE_UNIT, c.unit, right, (int)EQ_UNIT_Y + step, c.unit_ink);
}

// The ground line (D-16): 38 dashes of 2 x 1 every 6 pixels on row 160, from x 128, the last covering 350 and 351.
enum { EQ_GROUND_Y = 160, EQ_GROUND_LEFT = 128, EQ_GROUND_RIGHT = 352, EQ_DASH = 2, EQ_DASH_STEP = 6 };

template <class S>
void eq_paint_ground(S& s) {
    for (int x = (int)EQ_GROUND_LEFT; x < (int)EQ_GROUND_RIGHT; x += (int)EQ_DASH_STEP)
        s.box(x, (int)EQ_GROUND_Y, (int)EQ_DASH, 1, EQ_UNIT_INK);
}

// What stands on the bottom unit line, centred on the page, while the whole effect is switched off (D-15). It takes the
// place of v7's bottom line; its colour is a default of ours.
static const char EQ_SWITCHED_OFF[] = "SWITCHED OFF";

template <class S>
void eq_paint_page(S& s, const EqPageIn& page) {
    for (u32 b = 0; b < 4u; ++b) {
        u32 others = 0;
        for (u32 o = 0; o < 4u; ++o)
            if (o != b && page.band[o].readout != (u32)EQ_READ_NONE) others = 1;
        EqCorner c;
        eq_corner(b, page.band[b], page.effect_off ? 0u : others, page.effect_off, c);
        eq_paint_corner(s, b, c);
    }
    eq_paint_ground(s);
    if (page.effect_off) {
        int pen = (int)EQ_MIDDLE_X - ((eq_ink_left(EQ_FACE_UNIT, EQ_SWITCHED_OFF) + eq_ink_right(EQ_FACE_UNIT, EQ_SWITCHED_OFF)) >> 1);
        eq_text(s, EQ_FACE_UNIT, EQ_SWITCHED_OFF, pen, (int)EQ_UNIT_Y + (int)EQ_ROW_STEP, EQ_DIM_INK);
    }
}

// ---------------------------------------------------------------- the animals

// Where each band's animal stands (D-04): the x of its anchor. Its y is EQ_ANIMAL_FOOT_Y, the row its feet stand on (or a
// flier's centre), and a pose may move it by its own dy.
static const int EQ_SPOT_X[4] = { 172, 228, 282, 334 };

// What each band's spot shows: the animal (EQ_ANIMALS or more is none), its pose and whether it is hidden. effect_off hides
// all four (D-14). eq_paint_page and EqPageIn paint the corners and the ground line and know nothing of the animals.
struct EqAnimalIn { u32 animal, pose, hidden; };
struct EqAnimalsIn { u32 effect_off; EqAnimalIn band[4]; };

// Two cover bytes of 4 bits each from every byte of `in`, the first in the high half, as the 8-bit cover the paint call
// takes: a level 0 to 15 times 17 gives 0 to 255. n is the number of bytes written (even); a multiply by a constant and a
// shift: no division.
static inline void eq_unpack4(const unsigned char* in, unsigned char* out, u32 n) {
    for (u32 i = 0; i < (n >> 1); ++i) {
        out[2u * i] = (unsigned char)((in[i] >> 4) * 17u);
        out[2u * i + 1u] = (unsigned char)((in[i] & 15u) * 17u);
    }
}

// The frame side's room for one sprite unpacked (used only when the cover is kept at 4 bits).
static unsigned char eq_unpacked[EQ_ANIMAL_UNPACK_MOST];

// One sprite of a pose, `colour` over its cover, its top left dx, dy from (x, y). Nothing for a sprite that is none.
template <class S>
void eq_paint_sprite(S& s, unsigned short id, int x, int y, unsigned colour) {
    if (id == (unsigned short)EQ_SPRITE_NONE) return;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[id];
    if (sp.w == 0 || sp.h == 0) return;
    int w = (int)sp.w, h = (int)sp.h;
    if (EQ_ANIMAL_COVER_BITS == 4) {
        eq_unpack4(EQ_ANIMAL_COVER + sp.at, eq_unpacked, ((u32)w * (u32)h + 1u) & ~1u);
        s.mask(x + (int)sp.dx, y + (int)sp.dy, w, h, eq_unpacked, w, colour);
    } else {
        s.mask(x + (int)sp.dx, y + (int)sp.dy, w, h, EQ_ANIMAL_COVER + sp.at, w, colour);
    }
}

// One animal in one pose with its anchor at (x, y): its shadow in the unit grey, its ink, then its accent in the band's
// colour. Nothing for an animal or a pose that does not exist.
template <class S>
void eq_paint_animal(S& s, u32 band, u32 animal, u32 pose, int x, int y) {
    if (animal >= (u32)EQ_ANIMALS || pose >= (u32)EQ_POSES) return;
    const EqPose& p = EQ_ANIMAL_POSES[animal * (u32)EQ_POSES + pose];
    y += (int)p.dy;
    eq_paint_sprite(s, p.shadow, x, y, EQ_UNIT_INK);
    eq_paint_sprite(s, p.ink, x, y, EQ_NUMERAL_INK);
    eq_paint_sprite(s, p.accent, x, y, EQ_BAND_INK[band & 3u]);
}

// The four animals, after the page: nothing while the effect is switched off (D-14), nothing for a band that is hidden or
// has no animal.
template <class S>
void eq_paint_animals(S& s, const EqAnimalsIn& in) {
    if (in.effect_off) return;
    for (u32 b = 0; b < 4u; ++b) {
        const EqAnimalIn& a = in.band[b];
        if (a.hidden || a.animal >= (u32)EQ_ANIMALS) continue;
        eq_paint_animal(s, b, a.animal, a.pose, EQ_SPOT_X[b], EQ_ANIMAL_FOOT_Y[a.animal]);
    }
}
