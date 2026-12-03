// Tests of eq_page.h (and the glyphs of eq_glyphs.h) on a computer, through a sink that blends into a picture with the
// base's own rule. Not part of the pack. A passing run says the page's code and numbers are as written; it does not say
// the page looks right or works on the unit.
//
//   clang++ -std=c++14 -O2 -Wall -o /tmp/eq_page_tests tests_page.cpp && /tmp/eq_page_tests
//   /tmp/eq_page_tests --preview DIR      also writes DIR/rest.ppm, board.ppm, off-band.ppm, effect-off.ppm, gain.ppm,
//                                         gain-greyed.ppm, q-bell.ppm, q-cut.ppm, type.ppm, two-readouts.ppm and
//                                         widest.ppm, then silent, playing, animals-gain, animals-off-band,
//                                         animals-effect-off, roster and animal-NAME for each animal drawn, each with an @2x
//                                         twin (DIR: the session's scratch folder, never inside a repository)
//
// Each check prints one line ending PASS or FAIL; the program prints "N failure(s)" and answers N.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "eq_filter.h"        // its filter functions are tests.cpp's
#pragma clang diagnostic pop
#include "eq_page.h"
#include "eq_react.h"
#include "eq_turn.h"

static int failures = 0;

static void check(const char* label, bool ok, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
static void check(const char* label, bool ok, const char* fmt, ...) {
    char detail[768];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(detail, sizeof detail, fmt, args);
    va_end(args);
    if (!ok) ++failures;
    std::printf("%s %s  %s\n", label, detail, ok ? "PASS" : "FAIL");
}

// ---------------------------------------------------------------- the sink: the base's blend, into a 480 x 224 picture

enum { PIC_W = 480, PIC_H = 224, CALLS_MOST = 4096 };

struct Call { int is_box, x, y, w, h; unsigned colour; };

struct MacSink {
    unsigned short pic[PIC_W * PIC_H];
    Call calls[CALLS_MOST];
    int count;

    void reset() { std::memset(pic, 0, sizeof pic); count = 0; }

    void record(int is_box, int x, int y, int w, int h, unsigned colour) {
        if (count < CALLS_MOST) { Call c = { is_box, x, y, w, h, colour }; calls[count++] = c; }
    }

    // The base's op1f_paint_mask, per colour part: the part + (((the colour's part - the part) x weight) >> 8), the
    // weight being the cover + (cover >> 7); a cover of 0 is not stored; cut to the picture.
    void mask(int x, int y, int w, int h, const unsigned char* cover, int stride, unsigned colour) {
        record(0, x, y, w, h, colour);
        int red = (int)((colour >> 11) & 0x1fu), green = (int)((colour >> 5) & 0x3fu), blue = (int)(colour & 0x1fu);
        for (int c = 0; c < w; ++c)
            for (int r = 0; r < h; ++r) {
                int px = x + c, py = y + r;
                if (px < 0 || py < 0 || px >= PIC_W || py >= PIC_H) continue;
                int weight = cover[c + r * stride];
                if (weight == 0) continue;
                weight += weight >> 7;
                unsigned short& p = pic[py * PIC_W + px];
                int pr = p >> 11, pg = (p >> 5) & 0x3f, pb = p & 0x1f;
                pr += ((red - pr) * weight) >> 8;
                pg += ((green - pg) * weight) >> 8;
                pb += ((blue - pb) * weight) >> 8;
                p = (unsigned short)((pr << 11) | (pg << 5) | pb);
            }
    }

    void box(int x, int y, int w, int h, unsigned colour) {
        record(1, x, y, w, h, colour);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) {
                int px = x + c, py = y + r;
                if (px >= 0 && py >= 0 && px < PIC_W && py < PIC_H) pic[py * PIC_W + px] = (unsigned short)colour;
            }
    }
};

static MacSink sink;

// ---------------------------------------------------------------- what the pack's paint() does, mirrored

static const u32 STEP_LEAST[4] = { 14, 48, 48, 159 }, STEP_MOST[4] = { 111, 222, 222, 231 };
static const int STEP_FIRST[4] = { 56, 111, 159, 207 };
static const u32 KIND_FIRST[4] = { EQ_LSHELF, EQ_BELL, EQ_BELL, EQ_HSHELF };   // the kinds of the first settings
// The kinds each band offers, as the pack's eq.cpp lists them (the order press and turn steps through).
static const u32 OFFERS[4][6] = { { EQ_LSHELF, EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36, EQ_NOTCH },
                                  { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF, 0, 0 },
                                  { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_HSHELF, 0, 0 },
                                  { EQ_HSHELF, EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36, EQ_NOTCH } };
static const u32 OFFERED[4] = { 6, 4, 4, 6 };

static u32 held(int v, u32 least, u32 most) { return v < (int)least ? least : v > (int)most ? most : (u32)v; }

// A page of the four bands at the given kinds and heard values (steps; a heard value outside a band's range is held to
// it, as the pack's paint() does before eq_hz_of), or with nothing heard when `heard` is 0.
static EqPageIn page_kinds(const u32 kinds[4], const int steps[4], const u32 heard[4]) {
    EqPageIn page;
    page.effect_off = 0;
    for (u32 b = 0; b < 4u; ++b) {
        EqCornerIn& c = page.band[b];
        c.kind = kinds[b]; c.q = 1; c.gain = EQ_GAIN_ZERO; c.off = 0; c.readout = 0;
        c.heard = heard ? heard[b] : 1u;
        c.hz = c.heard ? eq_hz_of(held(steps[b], STEP_LEAST[b], STEP_MOST[b])) : 0u;
    }
    return page;
}

static EqPageIn page_at(const int steps[4], const u32 heard[4]) { return page_kinds(KIND_FIRST, steps, heard); }

static void note_scene();

static void paint(const EqPageIn& page) {
    sink.reset();
    eq_paint_page(sink, page);
    note_scene();
}

// The page and, over it, the animals: what paint() of the pack paints. paint() above stays the page alone, so every
// check of Phase 6 and its preview is as it was.
static void paint_scene(const EqPageIn& page, const EqAnimalsIn& anim) {
    sink.reset();
    eq_paint_page(sink, page);
    eq_paint_animals(sink, anim);
    note_scene();
}

// The ink of the masks in one corner of the page: a corner holds the masks that start left of x 120 (the left ones) or
// from x 360 (the right ones), above row 120 (the top ones) or from it. A part of it: the label rows, the numeral rows
// or the unit rows (the rows of the top corner; the bottom ones are EQ_ROW_STEP lower), or all.
struct Ink { int any, x0, y0, x1, y1, masks, boxes; };   // x1 and y1 exclusive
enum { PART_LABEL, PART_NUMERAL, PART_UNIT, PART_ALL };

static bool in_part(const Call& c, u32 band, int part) {
    u32 right = eq_corner_right(band), bottom = eq_corner_bottom(band);
    if (c.is_box && c.y == (int)EQ_GROUND_Y) return false;   // the ground line is no corner's
    if (c.x >= 120 && c.x < 360) return false;
    if ((c.x >= 360) != (right != 0) || (c.y >= 120) != (bottom != 0)) return false;
    int ry = c.y - (bottom ? (int)EQ_ROW_STEP : 0);
    int at = ry < 40 ? PART_LABEL : ry < 82 ? PART_NUMERAL : PART_UNIT;
    return part == PART_ALL || part == at;
}

static Ink ink_of(u32 band, int part) {
    Ink k = { 0, 0, 0, 0, 0, 0, 0 };
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!in_part(c, band, part)) continue;
        if (c.is_box) { ++k.boxes; continue; }
        ++k.masks;
        if (!k.any || c.x < k.x0) k.x0 = c.x;
        if (!k.any || c.y < k.y0) k.y0 = c.y;
        if (!k.any || c.x + c.w > k.x1) k.x1 = c.x + c.w;
        if (!k.any || c.y + c.h > k.y1) k.y1 = c.y + c.h;
        k.any = 1;
    }
    return k;
}

static const char* const CORNER[4] = { "top left", "bottom left", "top right", "bottom right" };

static const char* numeral_of(char* out, int step, u32 band) {
    const char* unit;
    return eq_hz_text(out, eq_hz_of(held(step, STEP_LEAST[band], STEP_MOST[band])), &unit);
}

// ---------------------------------------------------------------- the preview

static void widen(unsigned short p, unsigned char* rgb) {
    unsigned r = (p >> 11) & 0x1fu, g = (p >> 5) & 0x3fu, b = p & 0x1fu;
    rgb[0] = (unsigned char)((r << 3) | (r >> 2));
    rgb[1] = (unsigned char)((g << 2) | (g >> 4));
    rgb[2] = (unsigned char)((b << 3) | (b >> 2));
}

static bool write_ppm(const char* path, int scale) {
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", PIC_W * scale, PIC_H * scale);
    for (int y = 0; y < PIC_H; ++y)
        for (int ry = 0; ry < scale; ++ry)
            for (int x = 0; x < PIC_W; ++x) {
                unsigned char rgb[3];
                widen(sink.pic[y * PIC_W + x], rgb);
                for (int rx = 0; rx < scale; ++rx) std::fwrite(rgb, 1, 3, f);
            }
    return std::fclose(f) == 0;
}

// The picture in `sink`, written as NAME.ppm and NAME@2x.ppm in `dir`.
static void write_both(const char* dir, const char* name) {
    char one[512], two[512];
    std::snprintf(one, sizeof one, "%s/%s.ppm", dir, name);
    std::snprintf(two, sizeof two, "%s/%s@2x.ppm", dir, name);
    bool ok = write_ppm(one, 1) && write_ppm(two, 2);
    check("P.", ok, "preview written to %s and %s", one, two);
}

static EqPageIn page_read(const u32 kinds[4], u32 b, u32 what, u32 gain, u32 q);
static void sheet_of(u32 animal);
static void playing_scene(u32 phase, u32 strength);
static void state_scene(const EqPageIn& page);
static void roster_scene();

static void preview(const char* dir) {
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    paint(page_at(steps, 0));
    write_both(dir, "rest");
    // Board N's own example: LOW SHELF 120 HZ, BELL 400 HZ, BELL 2.5 KHZ, HIGH SHELF 8 KHZ.
    EqPageIn board = page_at(steps, 0);
    static const u32 BOARD_HZ[4] = { 120, 400, 2500, 8000 };
    for (u32 b = 0; b < 4u; ++b) board.band[b].hz = BOARD_HZ[b];
    paint(board);
    write_both(dir, "board");
    // Blue switched off by a hold; the whole effect switched off.
    EqPageIn off = page_at(steps, 0);
    off.band[0].off = 1;
    paint(off);
    write_both(dir, "off-band");
    off = page_at(steps, 0);
    off.effect_off = 1;
    paint(off);
    write_both(dir, "effect-off");
    // Board N's gain frame: blue LOW SHELF +6.0 DB, the others dimmed; and the greyed gain of an ochre notch.
    paint(page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1));
    write_both(dir, "gain");
    static const u32 NOTCH_KINDS[4] = { EQ_LSHELF, EQ_NOTCH, EQ_BELL, EQ_HSHELF };
    paint(page_read(NOTCH_KINDS, 1, EQ_READ_GAIN, 36, 1));
    write_both(dir, "gain-greyed");
    // A click: grey BELL at Q 2; blue HP 24 EXTREME with red LP 6 N/A; press+turn: ochre BAND PASS lit.
    paint(page_read(KIND_FIRST, 2, EQ_READ_Q, EQ_GAIN_ZERO, 2));
    write_both(dir, "q-bell");
    static const u32 CUTS[4] = { EQ_HP24, EQ_BELL, EQ_BELL, EQ_LP6 };
    EqPageIn cuts = page_read(CUTS, 0, EQ_READ_Q, EQ_GAIN_ZERO, 3);
    cuts.band[3].readout = EQ_READ_Q;
    paint(cuts);
    write_both(dir, "q-cut");
    static const u32 BPASS_KINDS[4] = { EQ_LSHELF, EQ_BPASS, EQ_BELL, EQ_HSHELF };
    paint(page_read(BPASS_KINDS, 1, EQ_READ_TYPE, EQ_GAIN_ZERO, 1));
    write_both(dir, "type");
    EqPageIn two = page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1);
    two.band[3].readout = EQ_READ_Q;
    two.band[3].q = 2;
    paint(two);
    write_both(dir, "two-readouts");
    // The widest readout of each corner at once: EXTREME on blue and red, -12.0 on ochre and grey.
    static const u32 WIDE_KINDS[4] = { EQ_HP36, EQ_LSHELF, EQ_HSHELF, EQ_LP36 };
    EqPageIn wide = page_read(WIDE_KINDS, 0, EQ_READ_Q, 0, 3);
    for (u32 b = 1; b < 3u; ++b) { wide.band[b].readout = EQ_READ_GAIN; wide.band[b].gain = 0; }
    wide.band[3].readout = EQ_READ_Q; wide.band[3].q = 3;
    paint(wide);
    write_both(dir, "widest");
    // The animals: the page at rest and playing, and a sheet of every animal drawn.
    playing_scene(0, 0);
    write_both(dir, "silent");
    playing_scene(2, 3);
    write_both(dir, "playing");
    // The page's states with the animals at rest (D-13 to D-15): a gain readout (blue's low shelf +6.0 DB, the whale BIG: board N's
    // gain frame), blue held off (its corner OFF, no whale), the whole effect switched off; and the roster, 14 at rest.
    state_scene(page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1));
    write_both(dir, "animals-gain");
    EqPageIn held_off = page_at(steps, 0);
    held_off.band[0].off = 1;
    state_scene(held_off);
    write_both(dir, "animals-off-band");
    EqPageIn all_off = page_at(steps, 0);
    all_off.effect_off = 1;
    state_scene(all_off);
    write_both(dir, "animals-effect-off");
    roster_scene();
    write_both(dir, "roster");
    for (u32 a = 0; a < (u32)EQ_ANIMALS; ++a) {
        if (EQ_ANIMAL_POSES[a * (u32)EQ_POSES + (u32)EQ_POSE_REST].ink == (unsigned short)EQ_SPRITE_NONE) continue;
        sheet_of(a);
        char name[64];
        std::snprintf(name, sizeof name, "animal-%s", EQ_ANIMAL_NAMES[a]);
        write_both(dir, name);
    }
}

// The sheet of one animal (D-03, for the owner's approval): 7 cells of 68 x 112 a row, two rows. Row 1 rest, build at strength 1 to
// 3, peak at 1 to 3; row 2 settle at 1 to 3, the two pops and the big pose. Each pose is painted by eq_paint_animal, in its
// band's colours, at the cell's anchor (the middle of the cell; 104 down for a ground animal, 60 for a flier), the cell framed by
// a 1 pixel box in the off colour. A pose that is not drawn leaves its cell empty.
static bool flier(u32 animal) { return animal == (u32)EQ_BIRD || animal == (u32)EQ_BAT || animal == (u32)EQ_BUTTERFLY; }

static void sheet_of(u32 animal) {
    sink.reset();
    for (u32 q = 0; q < (u32)EQ_POSES; ++q) {
        int col = (int)(q < 7u ? q : q - 7u), row = q < 7u ? 0 : 1;
        int x0 = 2 + col * 68, y0 = row * 112;
        sink.box(x0, y0, 68, 1, EQ_OFF_INK);
        sink.box(x0, y0 + 111, 68, 1, EQ_OFF_INK);
        sink.box(x0, y0, 1, 112, EQ_OFF_INK);
        sink.box(x0 + 67, y0, 1, 112, EQ_OFF_INK);
        eq_paint_animal(sink, (u32)EQ_ANIMAL_BAND[animal], animal, q, x0 + 34, y0 + (flier(animal) ? 60 : 104));
    }
    note_scene();
}

// The page with the four main animals in one phase of their loop at one strength (phase 0 the board's "silent" frame, phase 2
// at strength 3 its "sound playing" frame), through eq_animals_fill.
static void playing_scene(u32 phase, u32 strength) {
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    EqPageIn page = page_at(steps, 0);
    EqReactAll react;
    eq_react_clear(react);
    for (u32 b = 0; b < 4u; ++b) { react.band[b].phase = phase; react.band[b].strength = strength; }
    static const u32 index[4] = { 0, 0, 0, 0 };
    EqAnimalsIn anim;
    eq_animals_fill(anim, page, index, react, 0);
    paint_scene(page, anim);
}

// The page and, over it, the animals at rest (nothing playing, every band at its first place), through eq_animals_fill.
static void state_scene(const EqPageIn& page) {
    EqReactAll react;
    eq_react_clear(react);
    static const u32 index[4] = { 0, 0, 0, 0 };
    EqAnimalsIn anim;
    eq_animals_fill(anim, page, index, react, 0);
    paint_scene(page, anim);
}

// The roster at rest (plan 06, for the owner's look): one row a band, each animal of the band drawn by eq_paint_animal in its band's
// colours at REST, in a cell of 96 x 56 framed by a 1 pixel box in the off colour.
static void roster_scene() {
    sink.reset();
    for (u32 b = 0; b < 4u; ++b) {
        u32 col = 0;
        for (u32 a = 0; a < (u32)EQ_ANIMALS; ++a) {
            if ((u32)EQ_ANIMAL_BAND[a] != b) continue;
            int x0 = 2 + (int)col * 96, y0 = (int)b * 56;
            sink.box(x0, y0, 96, 1, EQ_OFF_INK);
            sink.box(x0, y0 + 55, 96, 1, EQ_OFF_INK);
            sink.box(x0, y0, 1, 56, EQ_OFF_INK);
            sink.box(x0 + 95, y0, 1, 56, EQ_OFF_INK);
            eq_paint_animal(sink, b, a, (u32)EQ_POSE_REST, x0 + 48, y0 + (flier(a) ? 28 : 50));
            ++col;
        }
    }
    note_scene();
}

// ---------------------------------------------------------------- the checks

static void checks_numerals() {
    // N. the first settings: the numerals and where their ink stands.
    int first[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    static const char* const WANT[4] = { "101", "494", "2", "7.9" };
    char text[12];
    for (u32 b = 0; b < 4u; ++b) {
        const char* got = numeral_of(text, first[b], b);
        check("1.", std::strcmp(got, WANT[b]) == 0, "band %u (%s) at its first step %d reads \"%s\" (want \"%s\")", b, CORNER[b], first[b], got, WANT[b]);
    }
    paint(page_at(first, 0));
    for (u32 b = 0; b < 4u; ++b) {
        Ink k = ink_of(b, PART_NUMERAL);
        bool bottom = eq_corner_bottom(b) != 0, right = eq_corner_right(b) != 0;
        int top_row = bottom ? 166 : 48, last_row = bottom ? 195 : 77;
        bool x_ok = right ? k.x1 == 458 : k.x0 == 22;
        bool y_ok = k.y0 == top_row && k.y1 - 1 == last_row;
        check("2.", k.any && x_ok && y_ok, "%s numeral \"%s\": ink columns %d..%d (%s), rows %d..%d (want %d..%d), %d masks",
              CORNER[b], WANT[b], k.x0, k.x1 - 1, right ? "ends at 458 exclusive" : "starts at 22", k.y0, k.y1 - 1, top_row, last_row, k.masks);
        check("3.", k.masks == (int)std::strlen(WANT[b]) && k.boxes == 0,
              "%s numeral is %d masks for %d characters, %d boxes (the numeral is masks only)", CORNER[b], k.masks, (int)std::strlen(WANT[b]), k.boxes);
    }
    // 4. nothing heard: "-" and nothing else.
    u32 none[4] = { 0, 0, 0, 0 };
    paint(page_at(first, none));
    const EqGlyph* dash = eq_glyph(EQ_FACE_BIG, '-');
    for (u32 b = 0; b < 4u; ++b) {
        Ink k = ink_of(b, PART_NUMERAL);
        bool right = eq_corner_right(b) != 0;
        bool x_ok = right ? k.x1 == 458 : k.x0 == 22;
        check("4.", k.masks == 1 && k.boxes == 0 && x_ok && k.x1 - k.x0 == (int)dash->w,
              "%s with nothing heard: %d mask(s), %d box(es), ink columns %d..%d (the dash is %d wide)", CORNER[b], k.masks, k.boxes, k.x0, k.x1 - 1, (int)dash->w);
    }
}

// The numeral's value as Hz: whole hertz below 1 kHz, tenths of a kHz above (so a rounded kHz is comparable with Hz).
static int shown_hz(const char* text, const char* unit) {
    int whole = 0, tenths = 0;
    const char* p = text;
    while (*p >= '0' && *p <= '9') whole = whole * 10 + (*p++ - '0');
    if (*p == '.') tenths = p[1] - '0';
    return std::strcmp(unit, "HZ") == 0 ? whole : whole * 1000 + tenths * 100;
}

static void checks_text() {
    // T. D-05 to D-07 on the hz_of the unit has shown since v1 (the blue top is 494; D-05's example says 495).
    struct Want { int step; const char* text; const char* unit; };
    static const Want WANT[] = { { 14, "30", "HZ" }, { 48, "80", "HZ" }, { 56, "101", "HZ" }, { 111, "494", "HZ" },
                                 { 135, "987", "HZ" }, { 136, "1", "KHZ" }, { 138, "1.1", "KHZ" }, { 158, "1.9", "KHZ" },
                                 { 159, "2", "KHZ" }, { 207, "7.9", "KHZ" }, { 222, "12.2", "KHZ" }, { 231, "15.8", "KHZ" } };
    char text[12];
    for (unsigned i = 0; i < sizeof WANT / sizeof WANT[0]; ++i) {
        const char* unit = "?";
        const char* got = eq_hz_text(text, eq_hz_of((u32)WANT[i].step), &unit);
        check("T.", std::strcmp(got, WANT[i].text) == 0 && std::strcmp(unit, WANT[i].unit) == 0,
              "step %d is %u Hz: \"%s\" %s (want \"%s\" %s)", WANT[i].step, eq_hz_of((u32)WANT[i].step), got, unit, WANT[i].text, WANT[i].unit);
    }
    struct Raw { u32 hz; const char* text; const char* unit; };
    static const Raw RAW[] = { { 999, "999", "HZ" }, { 1000, "1", "KHZ" }, { 1949, "1.9", "KHZ" }, { 1950, "2", "KHZ" },
                               { 2449, "2.4", "KHZ" }, { 2450, "2.5", "KHZ" }, { 12178, "12.2", "KHZ" } };
    for (unsigned i = 0; i < sizeof RAW / sizeof RAW[0]; ++i) {
        const char* unit = "?";
        const char* got = eq_hz_text(text, RAW[i].hz, &unit);
        check("T.", std::strcmp(got, RAW[i].text) == 0 && std::strcmp(unit, RAW[i].unit) == 0,
              "%u Hz rounds to \"%s\" %s (want \"%s\" %s)", RAW[i].hz, got, unit, RAW[i].text, RAW[i].unit);
    }
    // No letter in any numeral; every byte of every numeral (and "-") has a glyph in the BIG face; the value shown
    // never falls as the step rises; eq_hz_of is within 1 Hz of 20 x 2^(s/24).
    bool no_letter = true, covered = true, rising = true;
    int last = -1;
    for (u32 s = 14; s <= 231u; ++s) {
        const char* unit = "";
        const char* got = eq_hz_text(text, eq_hz_of(s), &unit);
        for (const char* c = got; *c; ++c) {
            if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')) no_letter = false;
            if (!eq_glyph(EQ_FACE_BIG, *c)) covered = false;
        }
        int v = shown_hz(got, unit);
        if (v < last) rising = false;
        last = v;
    }
    check("T.", no_letter, "no numeral of steps 14 to 231 holds a letter (the unit is the unit's)");
    check("T.", covered && eq_glyph(EQ_FACE_BIG, '-') != 0, "every byte of every numeral of steps 14 to 231, and \"-\", has a glyph in the BIG face");
    check("T.", rising, "the value shown never falls as the step rises, 14 to 231");
    double worst = 0;
    for (u32 s = 0; s < (u32)EQ_STEPS; ++s) {
        double exact = 20.0 * std::pow(2.0, s / 24.0), got = (double)eq_hz_of(s);
        if (std::fabs(got - exact) > worst) worst = std::fabs(got - exact);
    }
    check("T.", worst <= 1.0, "eq_hz_of within %.3f Hz of 20 x 2^(s/24) for steps 0 to %d (limit 1)", worst, (int)EQ_STEPS - 1);
}

// V. The frequency knob (eq_turn.h): a slow turn moves one value a detent, a fast one more, up to EQ_TURN_MOST; a turn the
// other way is fine at once; and eq_hz_of_fine reads the quarter steps between eq_hz_of's.
// A turn of `n` detents at `rate` detents a second, frames of `frame_ms`, one direction; the values moved and the most a detent.
static int turn_run(EqTurn& t, u32& ms, int n, double rate, u32 frame_ms, int dir, int* most = 0) {
    double owed = 0;
    int left = n, moved = 0, top = 0;
    while (left > 0) {
        ms += frame_ms;
        owed += rate * frame_ms / 1000.0;
        int d = (int)owed;
        if (d > left) d = left;
        owed -= d;
        left -= d;
        int m = eq_turn_step(t, d * EQ_DETENT * dir, ms);
        moved += m;
        if (d > 0 && (m < 0 ? -m : m) / d > top) top = (m < 0 ? -m : m) / d;
    }
    if (most) *most = top;
    return moved;
}

static void turn_rest(EqTurn& t, u32& ms, u32 frame_ms) {   // frames with no turn until the speed has leaked away
    for (int i = 0; i < 400 && t.speed != 0; ++i) { ms += frame_ms; eq_turn_step(t, 0, ms); }
}

static void checks_turn() {
    const u32 FRAMES[3] = { 17, 25, 40 };
    for (u32 f = 0; f < 3u; ++f) {
        u32 fm = FRAMES[f], ms = 1000;
        EqTurn t;
        eq_turn_clear(t);
        t.last_ms = ms;
        // Lone detents, half a second apart: one value each, both ways.
        int lone = 0;
        for (int i = 0; i < 20; ++i) { lone += turn_run(t, ms, 1, 1000.0, fm, 1); turn_rest(t, ms, fm); }
        int back = 0;
        for (int i = 0; i < 20; ++i) { back += turn_run(t, ms, 1, 1000.0, fm, -1); turn_rest(t, ms, fm); }
        check("V.", lone == 20 && back == -20, "frames of %u ms: 20 lone detents move %d values, 20 the other way %d (want 20 and -20)", fm, lone, back);
        // A slow steady turn (5 detents a second, 40 detents): one value a detent.
        int slow = turn_run(t, ms, 40, 5.0, fm, 1);
        turn_rest(t, ms, fm);
        check("V.", slow == 40, "frames of %u ms: 40 detents at 5 a second move %d values (want 40)", fm, slow);
        // Faster turns move more for the same 40 detents, and the fastest reaches the most a detent.
        int last = slow, most = 0;
        bool growing = true;
        const double RATES[5] = { 12.0, 20.0, 30.0, 45.0, 80.0 };
        for (int r = 0; r < 5; ++r) {
            int m = turn_run(t, ms, 40, RATES[r], fm, 1, &most);
            turn_rest(t, ms, fm);
            if (m < last) growing = false;
            last = m;
        }
        check("V.", growing && last > 40 * 16, "frames of %u ms: 40 detents move more the faster they turn (80 a second: %d values, more than 640)", fm, last);
        check("V.", most <= (int)EQ_TURN_MOST && most >= (int)EQ_TURN_MOST - 1, "frames of %u ms: at 80 detents a second a detent moves %d values (most %d)", fm, most, (int)EQ_TURN_MOST);
        // A fast sweep up, then at once one detent back: the first one back is a single value.
        turn_run(t, ms, 30, 80.0, fm, 1);
        ms += fm;
        int rev = eq_turn_step(t, -EQ_DETENT, ms);
        check("V.", rev == -1, "frames of %u ms: one detent back right after a fast sweep moves %d (want -1)", fm, rev);
        turn_rest(t, ms, fm);
    }
    // A stalled frame with a great turn: held to the most a detent, no overflow, and the speed held.
    EqTurn t;
    eq_turn_clear(t);
    int huge = eq_turn_step(t, 200 * EQ_DETENT, 5000);
    check("V.", huge > 0 && huge <= 64 * (int)EQ_TURN_MOST && t.speed <= (u32)EQ_TURN_SPEED_MOST,
          "200 detents in one frame move %d values (at most %d), speed %u", huge, 64 * (int)EQ_TURN_MOST, t.speed);
    // The gain never falls as the speed rises, from 1 a detent to the most.
    bool rising = true;
    u32 g0 = 0;
    for (u32 sp = 0; sp <= 70000u; sp += 16u) { u32 g = eq_turn_gain(sp); if (g < g0) rising = false; g0 = g; }
    check("V.", rising && eq_turn_gain(0) == 256u && eq_turn_gain(EQ_TURN_SLOW) == 256u && eq_turn_gain(70000u) == (u32)EQ_TURN_MOST * 256u,
          "the values a detent rise with the speed, 1 at rest and to %d, %d at the most", (int)EQ_TURN_SLOW, (int)EQ_TURN_MOST);
    // eq_hz_of_fine: a whole step is eq_hz_of's; every value of the four bands within 1 Hz of 20 x 2^(v/96), and rising.
    bool whole = true, up = true;
    double worst = 0;
    u32 last_hz = 0;
    for (u32 v = 14u * 4u; v <= 231u * 4u; ++v) {
        u32 hz = eq_hz_of_fine(v);
        if ((v & 3u) == 0u && hz != eq_hz_of(v >> 2)) whole = false;
        double exact = 20.0 * std::pow(2.0, v / 96.0);
        if (std::fabs(hz - exact) > worst) worst = std::fabs(hz - exact);
        if (hz < last_hz) up = false;
        last_hz = hz;
    }
    check("V.", whole && up && worst <= 1.0, "eq_hz_of_fine: whole steps are eq_hz_of's, rising, within %.3f Hz of 20 x 2^(v/96) for 56 to 924 (limit 1)", worst);
}

static void checks_placement() {
    // L. for each corner, the narrowest and the widest numeral its band's range can show.
    int first[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    char text[12];
    int widest[4];
    static unsigned short keep[PIC_W * PIC_H];
    for (u32 b = 0; b < 4u; ++b) {
        int narrow = -1, wide = -1, nw = 1 << 20, ww = -1;
        for (int s = (int)STEP_LEAST[b]; s <= (int)STEP_MOST[b]; ++s) {
            const char* t = numeral_of(text, s, b);
            int w = eq_ink_right(EQ_FACE_BIG, t) - eq_ink_left(EQ_FACE_BIG, t);
            if (w < nw) { nw = w; narrow = s; }
            if (w > ww) { ww = w; wide = s; }
        }
        widest[b] = wide;
        int picks[2] = { narrow, wide };
        for (int k = 0; k < 2; ++k) {
            int steps[4] = { first[0], first[1], first[2], first[3] };
            steps[b] = picks[k];
            paint(page_at(steps, 0));
            const char* t = numeral_of(text, picks[k], b);
            Ink ink = ink_of(b, PART_NUMERAL);
            bool bottom = eq_corner_bottom(b) != 0, right = eq_corner_right(b) != 0;
            int top_row = bottom ? 166 : 48, last_row = bottom ? 195 : 77;
            bool ok = ink.any && (right ? ink.x1 == 458 : ink.x0 == 22) && ink.y0 == top_row && ink.y1 - 1 == last_row &&
                      ink.masks == (int)std::strlen(t) && ink.boxes == 0;
            check("L.", ok, "%s, %s numeral of its range (step %d) \"%s\": ink columns %d..%d, rows %d..%d, %d masks",
                  CORNER[b], k ? "widest" : "narrowest", picks[k], t, ink.x0, ink.x1 - 1, ink.y0, ink.y1 - 1, ink.masks);
        }
        // A heard value outside the band's range is held to the range's end before it is shown.
        int low[4] = { first[0], first[1], first[2], first[3] }, edge[4] = { first[0], first[1], first[2], first[3] };
        low[b] = -40; edge[b] = (int)STEP_LEAST[b];
        paint(page_at(low, 0));
        std::memcpy(keep, sink.pic, sizeof keep);
        paint(page_at(edge, 0));
        bool same_low = std::memcmp(keep, sink.pic, sizeof keep) == 0;
        low[b] = 400; edge[b] = (int)STEP_MOST[b];
        paint(page_at(low, 0));
        std::memcpy(keep, sink.pic, sizeof keep);
        paint(page_at(edge, 0));
        bool same_high = std::memcmp(keep, sink.pic, sizeof keep) == 0;
        check("L.", same_low && same_high, "%s: a heard step of -40 or 400 is shown as the range's end (%u or %u)", CORNER[b], STEP_LEAST[b], STEP_MOST[b]);
        // Nothing heard for this band alone: a dash, and the band's corner has nothing else.
        u32 heard[4] = { 1, 1, 1, 1 };
        heard[b] = 0;
        paint(page_at(first, heard));
        Ink ink = ink_of(b, PART_NUMERAL);
        check("L.", ink.masks == 1 && ink.boxes == 0, "%s with nothing heard while the others are: %d mask(s) (the dash), %d box(es)", CORNER[b], ink.masks, ink.boxes);
    }
    // Ordering: the corners never overlap, so the painting order cannot change the picture (all four at their widest).
    paint(page_at(widest, 0));
    int overlaps = 0;
    for (int i = 0; i < sink.count; ++i)
        for (int j = i + 1; j < sink.count; ++j) {
            const Call &a = sink.calls[i], &b = sink.calls[j];
            bool same_corner = (a.x >= (int)EQ_MIDDLE_X) == (b.x >= (int)EQ_MIDDLE_X) && (a.y >= 120) == (b.y >= 120);
            if (same_corner) continue;
            if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) ++overlaps;
        }
    check("L.", overlaps == 0, "with every band at its widest numeral (steps %d %d %d %d) no mask of one corner meets another corner's (%d overlaps)",
          widest[0], widest[1], widest[2], widest[3], overlaps);
}

// ---------------------------------------------------------------- corners at rest, palette, adjacency

static MacSink other;      // a second picture, for what one text paints alone

// Does the part of the corner painted in `sink` hold exactly the masks of `text` painted alone in `face` and `colour`
// (the same rectangles, in the same order, in the same colour)?
static bool part_is(u32 band, int part, const EqFace& face, const char* text, int baseline, unsigned colour, bool masks_only = false) {
    other.reset();
    eq_text_at(other, face, text, eq_corner_right(band), baseline, colour);
    int n = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!in_part(c, band, part)) continue;
        if (masks_only && c.is_box) continue;
        if (n >= other.count) return false;
        const Call& e = other.calls[n++];
        if (c.is_box != e.is_box || c.x != e.x || c.y != e.y || c.w != e.w || c.h != e.h || c.colour != e.colour) return false;
    }
    return n == other.count;
}

static void checks_corners() {
    // C. the first settings at rest (LOW SHELF, BELL, BELL, HIGH SHELF at steps 56, 111, 159, 207).
    int first[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    static const char* const LABEL[4] = { "LOW SHELF", "BELL", "BELL", "HIGH SHELF" };
    static const char* const NUMERAL[4] = { "101", "494", "2", "7.9" };
    static const char* const UNIT[4] = { "HZ", "HZ", "KHZ", "KHZ" };
    paint(page_at(first, 0));
    for (u32 b = 0; b < 4u; ++b) {
        int step = eq_corner_bottom(b) ? (int)EQ_ROW_STEP : 0;
        bool label = part_is(b, PART_LABEL, EQ_FACE_LABEL, LABEL[b], (int)EQ_LABEL_Y + step, EQ_BAND_INK[b]);
        bool numeral = part_is(b, PART_NUMERAL, EQ_FACE_BIG, NUMERAL[b], (int)EQ_NUMERAL_Y + step, EQ_NUMERAL_INK);
        bool unit = part_is(b, PART_UNIT, EQ_FACE_UNIT, UNIT[b], (int)EQ_UNIT_Y + step, EQ_UNIT_INK);
        check("C.", label && numeral && unit, "%s: label \"%s\" in the band's colour %s, numeral \"%s\" in #ECECE6 %s, unit \"%s\" in #5A5A55 %s",
              CORNER[b], LABEL[b], label ? "yes" : "NO", NUMERAL[b], numeral ? "yes" : "NO", UNIT[b], unit ? "yes" : "NO");
        Ink l = ink_of(b, PART_LABEL), u = ink_of(b, PART_UNIT);
        bool right = eq_corner_right(b) != 0;
        bool x_ok = right ? l.x1 == 458 && u.x1 == 458 : l.x0 == 22 && u.x0 == 22;
        bool rows = l.y0 == 25 + step && l.y1 - 1 == 33 + step && u.y0 == 87 + step && u.y1 - 1 == 93 + step;
        check("C.", x_ok && rows, "%s: label rows %d..%d (want %d..%d), unit rows %d..%d (want %d..%d), edges %d/%d and %d/%d (%s)",
              CORNER[b], l.y0, l.y1 - 1, 25 + step, 33 + step, u.y0, u.y1 - 1, 87 + step, 93 + step, l.x0, l.x1, u.x0, u.x1,
              right ? "ends at 458 exclusive" : "starts at 22");
    }
    int dashes = 0, boxes = 0;
    bool dashes_ok = true;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!c.is_box) continue;
        ++boxes;
        if (c.y == 160 && c.w == 2 && c.h == 1 && c.colour == EQ_UNIT_INK && c.x == 128 + 6 * dashes) ++dashes; else dashes_ok = false;
    }
    check("C.", dashes_ok && dashes == 38 && boxes == 38, "the ground line is %d boxes of 2 x 1 at y 160, x = 128 + 6k, in #5A5A55 (want 38), and the page paints %d boxes in all", dashes, boxes);
}

static bool overlap(const Call& a, const Call& b);

// A corner holding exactly its label, numeral and unit texts in the given colours (a corner's parts as painted in `sink`);
// the numeral in `face` (the BIG face, or the MID face for a word). The label part's masks only: the lit label's underline
// is a box, which the caller checks apart.
static bool corner_in_face(u32 band, const char* label, unsigned label_ink, const EqFace& face, const char* numeral, unsigned numeral_ink,
                           const char* unit, unsigned unit_ink) {
    int step = eq_corner_bottom(band) ? (int)EQ_ROW_STEP : 0;
    return part_is(band, PART_LABEL, EQ_FACE_LABEL, label, (int)EQ_LABEL_Y + step, label_ink, true) &&
           part_is(band, PART_NUMERAL, face, numeral, (int)EQ_NUMERAL_Y + step, numeral_ink) &&
           part_is(band, PART_UNIT, EQ_FACE_UNIT, unit, (int)EQ_UNIT_Y + step, unit_ink);
}

static bool corner_is(u32 band, const char* label, unsigned label_ink, const char* numeral, unsigned numeral_ink, const char* unit, unsigned unit_ink) {
    return corner_in_face(band, label, label_ink, EQ_FACE_BIG, numeral, numeral_ink, unit, unit_ink);
}

static void checks_off() {
    // O. a band switched off by a hold (D-14, PAGE-05) and the whole effect switched off (D-15).
    int first[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    static const char* const LABEL[4] = { "LOW SHELF", "BELL", "BELL", "HIGH SHELF" };
    static const char* const NUMERAL[4] = { "101", "494", "2", "7.9" };
    static const char* const UNIT[4] = { "HZ", "HZ", "KHZ", "KHZ" };
    EqPageIn page = page_at(first, 0);
    page.band[0].off = 1;
    paint(page);
    bool blue = corner_is(0, LABEL[0], EQ_OFF_INK, NUMERAL[0], EQ_OFF_INK, "OFF", EQ_OFF_INK);
    bool rest = true;
    for (u32 b = 1; b < 4u; ++b) rest = rest && corner_is(b, LABEL[b], EQ_BAND_INK[b], NUMERAL[b], EQ_NUMERAL_INK, UNIT[b], EQ_UNIT_INK);
    check("O.", blue, "blue switched off: label \"%s\", numeral \"%s\" and unit \"OFF\" all in #373D42: %s", LABEL[0], NUMERAL[0], blue ? "yes" : "NO");
    check("O.", rest, "blue switched off: the other three corners are as at rest: %s", rest ? "yes" : "NO");
    // The off band's numeral follows the heard value: two values give two numerals, each as the frequency text says.
    int moved[4] = { 80, first[1], first[2], first[3] };
    char text[12];
    paint(page);
    static unsigned short before[PIC_W * PIC_H];
    std::memcpy(before, sink.pic, sizeof before);
    EqPageIn again = page_kinds(KIND_FIRST, moved, 0);
    again.band[0].off = 1;
    paint(again);
    bool follows = std::memcmp(before, sink.pic, sizeof before) != 0 &&
                   corner_is(0, LABEL[0], EQ_OFF_INK, numeral_of(text, 80, 0), EQ_OFF_INK, "OFF", EQ_OFF_INK);
    check("O.", follows, "blue switched off: heard step 56 (\"101\") and step 80 (\"%s\") give two different numerals: %s", numeral_of(text, 80, 0), follows ? "yes" : "NO");
    // Nothing heard while off: "-" and OFF.
    u32 none[4] = { 0, 1, 1, 1 };
    EqPageIn quiet = page_at(first, none);
    quiet.band[0].off = 1;
    paint(quiet);
    bool dash = corner_is(0, LABEL[0], EQ_OFF_INK, "-", EQ_OFF_INK, "OFF", EQ_OFF_INK);
    check("O.", dash, "blue switched off with nothing heard: \"-\" and OFF in #373D42: %s", dash ? "yes" : "NO");
    // The whole effect switched off: every corner an off band, SWITCHED OFF centred on the bottom unit line.
    EqPageIn gone = page_at(first, 0);
    gone.effect_off = 1;
    paint(gone);
    bool all_off = true;
    for (u32 b = 0; b < 4u; ++b) all_off = all_off && corner_is(b, LABEL[b], EQ_OFF_INK, NUMERAL[b], EQ_OFF_INK, "OFF", EQ_OFF_INK);
    check("O.", all_off, "effect switched off: every corner's label, numeral and unit OFF are in #373D42: %s", all_off ? "yes" : "NO");
    int x0 = 1 << 20, x1 = -1, y0 = 1 << 20, y1 = -1, masks = 0, colours = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (c.is_box || c.x < 120 || c.x >= 360) continue;
        ++masks;
        if (c.colour == EQ_DIM_INK) ++colours;
        if (c.x < x0) x0 = c.x;
        if (c.x + c.w > x1) x1 = c.x + c.w;
        if (c.y < y0) y0 = c.y;
        if (c.y + c.h > y1) y1 = c.y + c.h;
    }
    int centre2 = x0 + x1;   // twice the centre
    check("O.", masks == 11 && colours == 11 && centre2 >= 2 * 240 - 2 && centre2 <= 2 * 240 + 2 && y0 == 205 && y1 - 1 == 211,
          "effect switched off: SWITCHED OFF is %d masks (%d in #8A8A84), ink columns %d..%d (centre %d.%d, want within 1 of 240), rows %d..%d (want 205..211)",
          masks, colours, x0, x1 - 1, centre2 >> 1, (centre2 & 1) * 5, y0, y1 - 1);
    int meets = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& a = sink.calls[i];
        if (a.is_box || a.x < 120 || a.x >= 360) continue;
        for (int j = 0; j < sink.count; ++j) {
            const Call& b = sink.calls[j];
            if (!b.is_box && b.x >= 120 && b.x < 360) continue;
            if (b.is_box && b.y == (int)EQ_GROUND_Y) continue;
            if (overlap(a, b)) ++meets;
        }
    }
    int ground = 0;
    for (int i = 0; i < sink.count; ++i) if (sink.calls[i].is_box && sink.calls[i].y == (int)EQ_GROUND_Y) ++ground;
    check("O.", meets == 0 && ground == 38, "effect switched off: SWITCHED OFF meets no corner's rectangle (%d overlaps) and the ground line is still drawn (%d dashes)", meets, ground);
}

// The palette (PAGE-02): every colour the page hands over is one of eight, and every pixel outside the rectangles it
// painted is still 0. Run over every scene the tests paint.
static int scenes_seen = 0, palette_faults = 0, stray_pixels = 0;

static void note_scene() {
    static const unsigned PALETTE[8] = { EQ_NUMERAL_INK, EQ_UNIT_INK, EQ_DIM_INK, EQ_OFF_INK,
                                         EQ_BAND_INK[0], EQ_BAND_INK[1], EQ_BAND_INK[2], EQ_BAND_INK[3] };
    static unsigned char covered[PIC_W * PIC_H];
    std::memset(covered, 0, sizeof covered);
    ++scenes_seen;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        bool known = false;
        for (int p = 0; p < 8; ++p) if (c.colour == PALETTE[p]) known = true;
        if (!known) ++palette_faults;
        for (int y = c.y; y < c.y + c.h; ++y)
            for (int x = c.x; x < c.x + c.w; ++x)
                if (x >= 0 && y >= 0 && x < PIC_W && y < PIC_H) covered[y * PIC_W + x] = 1;
    }
    for (int i = 0; i < PIC_W * PIC_H; ++i) if (sink.pic[i] != 0 && !covered[i]) ++stray_pixels;
}

static bool overlap(const Call& a, const Call& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static void checks_adjacency() {
    // A. every kind a band offers, with its narrowest and widest frequency text, the other three corners at their widest
    // label and widest numeral: the corners never meet, each stays in its quadrant, none enters Phase 7's area.
    u32 widest_kind[4];
    int narrow_step[4], wide_step[4];
    char text[12];
    for (u32 b = 0; b < 4u; ++b) {
        int most = -1;
        for (u32 k = 0; k < OFFERED[b]; ++k) {
            const char* t = eq_kind_name(OFFERS[b][k]);
            int w = eq_ink_right(EQ_FACE_LABEL, t) - eq_ink_left(EQ_FACE_LABEL, t);
            if (w > most) { most = w; widest_kind[b] = OFFERS[b][k]; }
        }
        int nw = 1 << 20, ww = -1;
        narrow_step[b] = wide_step[b] = (int)STEP_LEAST[b];
        for (int s = (int)STEP_LEAST[b]; s <= (int)STEP_MOST[b]; ++s) {
            const char* t = numeral_of(text, s, b);
            int w = eq_ink_right(EQ_FACE_BIG, t) - eq_ink_left(EQ_FACE_BIG, t);
            if (w < nw) { nw = w; narrow_step[b] = s; }
            if (w > ww) { ww = w; wide_step[b] = s; }
        }
    }
    for (u32 b = 0; b < 4u; ++b) {
        int scenes = 0, faults = 0;
        for (u32 k = 0; k < OFFERED[b]; ++k)
            for (int v = 0; v < 2; ++v) {
                EqCornerIn in[4];
                for (u32 o = 0; o < 4u; ++o) {
                    in[o].kind = widest_kind[o]; in[o].q = 1; in[o].gain = EQ_GAIN_ZERO; in[o].off = 0; in[o].heard = 1; in[o].readout = 0;
                    in[o].hz = eq_hz_of((u32)wide_step[o]);
                }
                in[b].kind = OFFERS[b][k];
                in[b].hz = eq_hz_of((u32)(v ? wide_step[b] : narrow_step[b]));
                sink.reset();
                int begin[4], end[4];
                for (u32 o = 0; o < 4u; ++o) {
                    EqCorner c;
                    eq_corner(o, in[o], 0, 0, c);
                    begin[o] = sink.count;
                    eq_paint_corner(sink, o, c);
                    end[o] = sink.count;
                }
                ++scenes;
                for (u32 o = 0; o < 4u; ++o) {
                    bool right = eq_corner_right(o) != 0, bottom = eq_corner_bottom(o) != 0;
                    for (int i = begin[o]; i < end[o]; ++i) {
                        const Call& c = sink.calls[i];
                        bool x_ok = right ? c.x >= (int)EQ_MIDDLE_X : c.x + c.w <= (int)EQ_MIDDLE_X;
                        bool y_ok = bottom ? c.y >= 112 : c.y + c.h <= 112;
                        bool phase7 = c.x < 352 && c.x + c.w > 128 && c.y < 160 && c.y + c.h > 90;
                        if (!x_ok || !y_ok || phase7) ++faults;
                        for (u32 p = o + 1; p < 4u; ++p)
                            for (int j = begin[p]; j < end[p]; ++j) if (overlap(c, sink.calls[j])) ++faults;
                    }
                }
            }
        check("A.", faults == 0, "%s with each of its %u kinds at its narrowest (step %d) and widest (step %d) frequency, the others widest: %d scenes, %d faults",
              CORNER[b], (unsigned)OFFERED[b], narrow_step[b], wide_step[b], scenes, faults);
    }
}

static const unsigned char* cover_of(const EqGlyph* g) { return EQ_COVER + g->at; }

static void checks_glyphs() {
    // G. the BIG glyphs: inside the cap rows; a crisp stem on the 1; the 0's arcs touch the first and last rows at the
    // peak; no cover above the peak; a lighter stroke than a full pixel. These hold for any NUMERAL_STROKE from 0.4 to 1.0.
    static const EqFace* const FACE[4] = { &EQ_FACE_BIG, &EQ_FACE_LABEL, &EQ_FACE_UNIT, &EQ_FACE_MID };
    static const char* const FACE_NAME[4] = { "BIG", "LABEL", "UNIT", "MID" };
    for (int f = 0; f < 4; ++f) {
        bool inside = true;
        int glyphs = 0;
        for (int c = 32; c < 128; ++c) {
            const EqGlyph* g = eq_glyph(*FACE[f], (char)c);
            if (!g) continue;
            ++glyphs;
            if (g->dy < -(int)FACE[f]->cap || (int)g->dy + (int)g->h > 0) inside = false;
        }
        check("G.", inside, "all %d %s glyphs lie within the cap rows (dy >= -%d, dy + h <= 0)", glyphs, FACE_NAME[f], (int)FACE[f]->cap);
    }
    check("G.", EQ_FACE_LABEL.cap == EQ_LABEL_CAP && EQ_LABEL_CAP == 9 && EQ_FACE_UNIT.cap == EQ_UNIT_CAP && EQ_UNIT_CAP == 7,
          "the LABEL face has cap %d and the UNIT face cap %d (want 9 and 7)", (int)EQ_LABEL_CAP, (int)EQ_UNIT_CAP);
    // Every type label has all its glyphs in the LABEL face; the units' texts are covered by the UNIT face.
    bool labels = true;
    for (u32 k = 1; k < (u32)EQ_KINDS; ++k)
        for (const char* c = eq_kind_name(k); *c; ++c)
            if (!eq_glyph(EQ_FACE_LABEL, *c)) { labels = false; std::printf("   no LABEL glyph for '%c' of \"%s\"\n", *c, eq_kind_name(k)); }
    check("G.", labels && eq_kind_name(0)[0] == 0 && eq_kind_name(EQ_KINDS)[0] == 0 && std::strcmp(eq_kind_name(EQ_BELL), "BELL") == 0,
          "every byte of the kind names 1 to %d has a glyph in the LABEL face; kind 0 and kind %d have no name", (int)EQ_KINDS - 1, (int)EQ_KINDS);
    static const char* const UNITS[6] = { "HZ", "KHZ", "DB", "Q", "OFF", EQ_SWITCHED_OFF };
    for (int u = 0; u < 6; ++u) {
        bool covered = true;
        for (const char* c = UNITS[u]; *c; ++c)
            if (!eq_glyph(EQ_FACE_UNIT, *c)) covered = false;
        check("G.", covered, "\"%s\" is covered by the UNIT face", UNITS[u]);
    }
    // The H of the LABEL face: two columns at the peak over at least 7 of its 9 rows. "LOW SHELF" is 60 to 80 px wide.
    const EqGlyph* hh = eq_glyph(EQ_FACE_LABEL, 'H');
    int tall_columns = 0;
    for (int c = 0; c < (int)hh->w; ++c) {
        int rows = 0;
        for (int r = 0; r < (int)hh->h; ++r) if (cover_of(hh)[r * hh->w + c] == EQ_LABEL_PEAK) ++rows;
        if (rows >= 7) ++tall_columns;
    }
    check("G.", tall_columns == 2, "the LABEL H has %d columns at the peak (%d) over at least 7 of its %d rows (want 2)", tall_columns, (int)EQ_LABEL_PEAK, (int)hh->h);
    int wide = eq_ink_right(EQ_FACE_LABEL, "LOW SHELF") - eq_ink_left(EQ_FACE_LABEL, "LOW SHELF");
    check("G.", wide >= 60 && wide <= 80, "\"LOW SHELF\" in the LABEL face is %d px of ink wide (want 60 to 80, the board's is about 70)", wide);
    const EqGlyph* one = eq_glyph(EQ_FACE_BIG, '1');
    const unsigned char* c1 = cover_of(one);
    int best_rows = 0, best_col = -1;
    for (int c = 0; c < (int)one->w; ++c) {
        int rows = 0;
        for (int r = 0; r < (int)one->h; ++r) {
            bool peak = c1[r * one->w + c] == EQ_BIG_PEAK;
            bool left = c == 0 || c1[r * one->w + c - 1] == 0, right = c == (int)one->w - 1 || c1[r * one->w + c + 1] == 0;
            if (peak && left && right) ++rows;
        }
        if (rows > best_rows) { best_rows = rows; best_col = c; }
    }
    check("G.", best_rows >= 26, "the 1's stem: column %d is at the peak (%d) on %d rows with its neighbours at 0 (want at least 26)", best_col, (int)EQ_BIG_PEAK, best_rows);
    const EqGlyph* zero = eq_glyph(EQ_FACE_BIG, '0');
    const unsigned char* c0 = cover_of(zero);
    bool top = false, bottom = false;
    for (int c = 0; c < (int)zero->w; ++c) {
        if (c0[c] == EQ_BIG_PEAK) top = true;
        if (c0[(zero->h - 1) * zero->w + c] == EQ_BIG_PEAK) bottom = true;
    }
    check("G.", top && bottom, "the 0 has the peak cover in its top row (%s) and its bottom row (%s)", top ? "yes" : "no", bottom ? "yes" : "no");
    unsigned most = 0;
    for (unsigned i = 0; i < (unsigned)sizeof EQ_COVER; ++i) if (EQ_COVER[i] > most) most = EQ_COVER[i];
    unsigned peaks = (unsigned)EQ_BIG_PEAK;
    if ((unsigned)EQ_LABEL_PEAK > peaks) peaks = (unsigned)EQ_LABEL_PEAK;
    if ((unsigned)EQ_UNIT_PEAK > peaks) peaks = (unsigned)EQ_UNIT_PEAK;
    check("G.", most == peaks, "the highest cover byte of the table is %u, the highest face peak (BIG %d, LABEL %d, UNIT %d)",
          most, (int)EQ_BIG_PEAK, (int)EQ_LABEL_PEAK, (int)EQ_UNIT_PEAK);
    check("G.", (int)EQ_BIG_PEAK < 255, "the BIG peak is %d, below 255: a stroke lighter than a full pixel", (int)EQ_BIG_PEAK);
}

// ---------------------------------------------------------------- readouts (gain, Q, type)

// A page of the first settings at the given kinds, with `what` shown on band `b` (gain `gain`, Q `q`).
static EqPageIn page_read(const u32 kinds[4], u32 b, u32 what, u32 gain, u32 q) {
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    EqPageIn page = page_kinds(kinds, steps, 0);
    page.band[b].readout = what;
    page.band[b].gain = gain;
    page.band[b].q = q;
    return page;
}

// The other three corners as at rest but with their numerals dimmed.
static bool others_dimmed(u32 shown_band, const char* const label[4], const char* const numeral[4], const char* const unit[4]) {
    bool ok = true;
    for (u32 b = 0; b < 4u; ++b) {
        if (b == shown_band) continue;
        ok = ok && corner_is(b, label[b], EQ_BAND_INK[b], numeral[b], EQ_DIM_INK, unit[b], EQ_UNIT_INK);
    }
    return ok;
}

static void checks_gain_readout() {
    // R. eq_gain_text.
    struct GT { u32 gain; const char* text; };
    static const GT GAIN_TEXTS[] = { { 24, "0.0" }, { 25, "+0.5" }, { 36, "+6.0" }, { 48, "+12.0" }, { 0, "-12.0" }, { 23, "-0.5" } };
    char text[12];
    for (unsigned i = 0; i < sizeof GAIN_TEXTS / sizeof GAIN_TEXTS[0]; ++i) {
        eq_gain_text(text, GAIN_TEXTS[i].gain);
        check("R.", std::strcmp(text, GAIN_TEXTS[i].text) == 0, "gain %u reads \"%s\" (want \"%s\")", GAIN_TEXTS[i].gain, text, GAIN_TEXTS[i].text);
    }
    bool all_texts = true, covered = true;
    for (u32 g = 0; g < (u32)EQ_GAINS; ++g) {
        eq_gain_text(text, g);
        int half = (int)g - (int)EQ_GAIN_ZERO, a = half < 0 ? -half : half;
        char want[12];
        if (half == 0) std::snprintf(want, sizeof want, "0.0");
        else std::snprintf(want, sizeof want, "%c%d.%d", half < 0 ? '-' : '+', a / 2, (a % 2) * 5);
        if (std::strcmp(text, want) != 0) { all_texts = false; std::printf("   gain %u reads \"%s\" (want \"%s\")\n", g, text, want); }
        for (const char* c = text; *c; ++c) if (!eq_glyph(EQ_FACE_BIG, *c)) covered = false;
    }
    check("R.", all_texts, "every gain text of gains 0 to %d is the sign, the whole dB, a dot and .0 or .5 (zero \"0.0\")", (int)EQ_GAINS - 1);
    check("R.", covered, "every byte of every gain text has a glyph in the BIG face");
    // R. eq_has_gain and eq_gain_after (D-13): the function take_gestures calls.
    bool has = true;
    for (u32 k = 1; k < (u32)EQ_KINDS; ++k) {
        u32 want = k == (u32)EQ_BELL || k == (u32)EQ_LSHELF || k == (u32)EQ_HSHELF;
        if ((eq_has_gain(k) != 0) != (want != 0)) has = false;
    }
    check("R.", has, "eq_has_gain is true for bell, low shelf and high shelf, false for the other kinds 1 to %d", (int)EQ_KINDS - 1);
    check("R.", eq_gain_after(EQ_BELL, 30, 3) == 33 && eq_gain_after(EQ_BELL, 47, 5) == 48 && eq_gain_after(EQ_LSHELF, 1, -5) == 0 &&
                eq_gain_after(EQ_HSHELF, 24, 0) == 24 && eq_gain_after(EQ_HSHELF, 24, 60) == 48 && eq_gain_after(EQ_HSHELF, 24, -60) == 0,
          "eq_gain_after: bell 30+3 = %u, bell 47+5 held at %u, low shelf 1-5 held at %u, high shelf 24+0 = %u", eq_gain_after(EQ_BELL, 30, 3),
          eq_gain_after(EQ_BELL, 47, 5), eq_gain_after(EQ_LSHELF, 1, -5), eq_gain_after(EQ_HSHELF, 24, 0));
    bool kept = eq_gain_after(EQ_NOTCH, 30, 3) == 30 && eq_gain_after(EQ_BPASS, 30, -3) == 30;
    static const int STEPS[4] = { 1, -1, 60, -60 };
    for (u32 k = 1; k <= 8u; ++k)
        for (int i = 0; i < 4; ++i) if (eq_gain_after(k, 30, STEPS[i]) != 30) kept = false;
    for (u32 k = (u32)EQ_NOTCH; k <= (u32)EQ_BPASS; ++k)
        for (int i = 0; i < 4; ++i) if (eq_gain_after(k, 30, STEPS[i]) != 30) kept = false;
    check("R.", kept, "eq_gain_after leaves gain 30 at 30 for every cut, the notch and the band-pass, for steps +1, -1, +60, -60 (D-13)");
    // R. the readout's timing, wrap-safe.
    EqReadout r;
    r.what = 0; r.until = 0;
    eq_readout_set(r, EQ_READ_GAIN, 1000);
    check("R.", eq_readout_live(r, 1000) == (u32)EQ_READ_GAIN && eq_readout_live(r, 2499) == (u32)EQ_READ_GAIN && eq_readout_live(r, 2500) == 0,
          "a readout set at ms 1000 is live at 1000 and 2499 and not at 2500");
    eq_readout_set(r, EQ_READ_GAIN, 2000);
    check("R.", eq_readout_live(r, 3499) == (u32)EQ_READ_GAIN && eq_readout_live(r, 3500) == 0, "set again at 2000 it is live at 3499 and not at 3500");
    eq_readout_set(r, EQ_READ_Q, 0xFFFFFC00u);
    check("R.", eq_readout_live(r, 0xFFFFFFFFu) == (u32)EQ_READ_Q && eq_readout_live(r, 0x00000100u) == (u32)EQ_READ_Q &&
                eq_readout_live(r, 0xFFFFFC00u + (u32)EQ_READOUT_MS) == 0 && (u32)EQ_READOUT_MS == 1500u,
          "set at ms 0xFFFFFC00 it is live at 0xFFFFFFFF and at 0x100 (the clock wrapped) and not at 0xFFFFFC00 + 1500");
    eq_readout_clear(r);
    check("R.", eq_readout_live(r, 0xFFFFFC01u) == 0, "after eq_readout_clear it is not live");
    EqReadout none;
    none.what = 0; none.until = 1u << 31;
    check("R.", eq_readout_live(none, 0) == 0, "a readout whose what is 0 is never live");

    // R. the corners. Board N's gain frame: blue LOW SHELF +6.0 DB, the other three dimmed.
    static const char* const LABEL[4] = { "LOW SHELF", "BELL", "BELL", "HIGH SHELF" };
    static const char* const NUMERAL[4] = { "101", "494", "2", "7.9" };
    static const char* const UNIT[4] = { "HZ", "HZ", "KHZ", "KHZ" };
    paint(page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1));
    bool shown = corner_is(0, "LOW SHELF", EQ_BAND_INK[0], "+6.0", EQ_BAND_INK[0], "DB", EQ_BAND_INK[0]);
    check("R.", shown, "blue LOW SHELF gain 36 with a gain readout: label, numeral \"+6.0\" and unit DB all in blue: %s", shown ? "yes" : "NO");
    bool dim = others_dimmed(0, LABEL, NUMERAL, UNIT);
    check("R.", dim, "the other three corners keep their labels and units, their numerals in #8A8A84: %s", dim ? "yes" : "NO");
    // The greyed gain: an ochre notch keeps its band-coloured label and shows the gain in #5A5A55.
    static const u32 NOTCH_KINDS[4] = { EQ_LSHELF, EQ_NOTCH, EQ_BELL, EQ_HSHELF };
    paint(page_read(NOTCH_KINDS, 1, EQ_READ_GAIN, 36, 1));
    bool grey = corner_is(1, "NOTCH", EQ_BAND_INK[1], "+6.0", EQ_UNIT_INK, "DB", EQ_UNIT_INK);
    check("R.", grey, "ochre NOTCH gain 36 with a gain readout: label \"NOTCH\" in ochre, numeral \"+6.0\" and unit DB greyed in #5A5A55: %s", grey ? "yes" : "NO");
    bool all_grey = true;
    for (u32 k = 1; k < (u32)EQ_KINDS; ++k) {
        if (k == (u32)EQ_BELL || k == (u32)EQ_LSHELF || k == (u32)EQ_HSHELF) continue;
        u32 kinds[4] = { KIND_FIRST[0], k, KIND_FIRST[2], KIND_FIRST[3] };
        paint(page_read(kinds, 1, EQ_READ_GAIN, 36, 1));
        if (!part_is(1, PART_NUMERAL, EQ_FACE_BIG, "+6.0", (int)EQ_NUMERAL_Y + (int)EQ_ROW_STEP, EQ_UNIT_INK)) all_grey = false;
    }
    check("R.", all_grey, "every kind without gain (the cuts, notch, band-pass) shows the remembered gain greyed in #5A5A55");
    // A readout wins over the off-band style; without it the corner is the off style.
    EqPageIn off = page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1);
    off.band[0].off = 1;
    paint(off);
    bool wins = corner_is(0, "LOW SHELF", EQ_BAND_INK[0], "+6.0", EQ_BAND_INK[0], "DB", EQ_BAND_INK[0]);
    off.band[0].readout = 0;
    paint(off);
    bool style = corner_is(0, "LOW SHELF", EQ_OFF_INK, "101", EQ_OFF_INK, "OFF", EQ_OFF_INK);
    check("R.", wins && style, "blue switched off: a gain readout shows in blue (%s); without it the corner is the off style (%s)", wins ? "yes" : "NO", style ? "yes" : "NO");
    // The effect switched off: no readout shows and nothing is dimmed by one.
    EqPageIn gone = page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1);
    gone.effect_off = 1;
    paint(gone);
    static unsigned short with_read[PIC_W * PIC_H];
    std::memcpy(with_read, sink.pic, sizeof with_read);
    gone.band[0].readout = 0;
    paint(gone);
    check("R.", std::memcmp(with_read, sink.pic, sizeof with_read) == 0, "effect off: a readout changes nothing on the page");
}

// The Q and type readouts, what a gesture shows, and the extended adjacency and encoding checks.

static bool is_cut(u32 kind) { return kind >= (u32)EQ_HP6 && kind <= (u32)EQ_LP36; }

// The boxes in the corner of a band (the lit label's underline), as the sink saw them.
static int boxes_in(u32 band, Call* first) {
    int n = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!c.is_box || !in_part(c, band, PART_ALL)) continue;
        if (n == 0 && first) *first = c;
        ++n;
    }
    return n;
}

// Four corners painted as eq_paint_page paints them (others_read from the readouts), without the ground line: the faults
// of the adjacency check: a mask or box outside its corner's quadrant, inside Phase 7's area (x 128..351, y 90..159), or
// meeting another corner's. The scene is noted for the palette check.
static int scene_faults(const EqCornerIn in[4]) {
    sink.reset();
    int begin[4], end[4], faults = 0;
    for (u32 o = 0; o < 4u; ++o) {
        u32 others = 0;
        for (u32 q = 0; q < 4u; ++q) if (q != o && in[q].readout != (u32)EQ_READ_NONE) others = 1;
        EqCorner c;
        eq_corner(o, in[o], others, 0, c);
        begin[o] = sink.count;
        eq_paint_corner(sink, o, c);
        end[o] = sink.count;
    }
    for (u32 o = 0; o < 4u; ++o) {
        bool right = eq_corner_right(o) != 0, bottom = eq_corner_bottom(o) != 0;
        for (int i = begin[o]; i < end[o]; ++i) {
            const Call& c = sink.calls[i];
            bool x_ok = right ? c.x >= (int)EQ_MIDDLE_X : c.x + c.w <= (int)EQ_MIDDLE_X;
            bool y_ok = bottom ? c.y >= 112 : c.y + c.h <= 112;
            bool phase7 = c.x < 352 && c.x + c.w > 128 && c.y < 160 && c.y + c.h > 90;
            if (!x_ok || !y_ok || phase7) ++faults;
            for (u32 p = o + 1; p < 4u; ++p)
                for (int j = begin[p]; j < end[p]; ++j) if (overlap(c, sink.calls[j])) ++faults;
        }
    }
    note_scene();
    return faults;
}

static void checks_q_type_readout() {
    // R. eq_q_text.
    struct QT { u32 kind; const char* t[4]; };
    static const QT QTS[] = {
        { EQ_BELL, { "0.5", "1", "2", "4" } }, { EQ_NOTCH, { "0.5", "1", "2", "4" } }, { EQ_BPASS, { "0.5", "1", "2", "4" } },
        { EQ_LSHELF, { "0.5", "0.7", "1", "1.4" } }, { EQ_HSHELF, { "0.5", "0.7", "1", "1.4" } },
        { EQ_HP12, { "FLAT", "MILD", "STRONG", "EXTREME" } }, { EQ_HP24, { "FLAT", "MILD", "STRONG", "EXTREME" } },
        { EQ_HP36, { "FLAT", "MILD", "STRONG", "EXTREME" } }, { EQ_LP12, { "FLAT", "MILD", "STRONG", "EXTREME" } },
        { EQ_LP24, { "FLAT", "MILD", "STRONG", "EXTREME" } }, { EQ_LP36, { "FLAT", "MILD", "STRONG", "EXTREME" } },
        { EQ_HP6, { "N/A", "N/A", "N/A", "N/A" } }, { EQ_LP6, { "N/A", "N/A", "N/A", "N/A" } } };
    for (unsigned i = 0; i < sizeof QTS / sizeof QTS[0]; ++i) {
        bool ok = true;
        for (u32 q = 0; q < 4u; ++q) if (std::strcmp(eq_q_text(QTS[i].kind, q), QTS[i].t[q]) != 0) ok = false;
        check("R.", ok, "eq_q_text of kind %u (%s) for q 0 to 3 is \"%s\", \"%s\", \"%s\", \"%s\": %s", QTS[i].kind, eq_kind_name(QTS[i].kind),
              QTS[i].t[0], QTS[i].t[1], QTS[i].t[2], QTS[i].t[3], ok ? "yes" : "NO");
    }
    // R. eq_readout_pick: gain over Q over type.
    check("R.", eq_readout_pick(1, 0, 0) == (u32)EQ_READ_GAIN && eq_readout_pick(-1, 0, 0) == (u32)EQ_READ_GAIN && eq_readout_pick(0, 0, 1) == (u32)EQ_READ_Q &&
                eq_readout_pick(0, 1, 0) == (u32)EQ_READ_TYPE && eq_readout_pick(0, -2, 0) == (u32)EQ_READ_TYPE && eq_readout_pick(1, 1, 1) == (u32)EQ_READ_GAIN &&
                eq_readout_pick(0, 1, 1) == (u32)EQ_READ_Q && eq_readout_pick(0, 0, 0) == (u32)EQ_READ_NONE,
          "eq_readout_pick: gain alone, click alone, kind alone, all three (gain), click and kind (Q), nothing (none)");

    static const char* const LABEL[4] = { "LOW SHELF", "BELL", "BELL", "HIGH SHELF" };
    static const char* const NUMERAL[4] = { "101", "494", "2", "7.9" };
    static const char* const UNIT[4] = { "HZ", "HZ", "KHZ", "KHZ" };
    // R. a Q readout on a bell: grey BELL, Q 2: numeral "2" and unit Q in the band's grey, the others dimmed.
    paint(page_read(KIND_FIRST, 2, EQ_READ_Q, EQ_GAIN_ZERO, 2));
    bool q_bell = corner_is(2, "BELL", EQ_BAND_INK[2], "2", EQ_BAND_INK[2], "Q", EQ_BAND_INK[2]);
    check("R.", q_bell, "grey BELL with a Q readout at Q 2: numeral \"2\" and unit Q in the band's colour: %s", q_bell ? "yes" : "NO");
    bool q_dim = others_dimmed(2, LABEL, NUMERAL, UNIT);
    check("R.", q_dim, "the other three corners keep their labels and units, their numerals in #8A8A84: %s", q_dim ? "yes" : "NO");
    // R. every cut: the resonance words and N/A in the MID face on the numeral's baseline.
    static const u32 HP[4] = { EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36 }, LP[4] = { EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36 };
    bool words = true, rows = true;
    int bad = 0;
    for (u32 side = 0; side < 2u; ++side)
        for (u32 k = 0; k < 4u; ++k)
            for (u32 q = 0; q < 4u; ++q) {
                u32 band = side ? 3u : 0u, kind = side ? LP[k] : HP[k];
                u32 kinds[4] = { KIND_FIRST[0], KIND_FIRST[1], KIND_FIRST[2], KIND_FIRST[3] };
                kinds[band] = kind;
                paint(page_read(kinds, band, EQ_READ_Q, EQ_GAIN_ZERO, q));
                const char* want = eq_q_text(kind, q);
                bool ok = corner_in_face(band, eq_kind_name(kind), EQ_BAND_INK[band], EQ_FACE_MID, want, EQ_BAND_INK[band], "Q", EQ_BAND_INK[band]);
                if (!ok) { words = false; ++bad; }
                Ink ink = ink_of(band, PART_NUMERAL);
                bool bottom = eq_corner_bottom(band) != 0, right = eq_corner_right(band) != 0;
                int top_row = bottom ? 180 : 62, last_row = bottom ? 195 : 77;
                if (!(ink.any && ink.y0 == top_row && ink.y1 - 1 == last_row && (right ? ink.x1 == 458 : ink.x0 == 22))) {
                    rows = false;
                    std::printf("   kind %u q %u \"%s\": ink columns %d..%d rows %d..%d\n", kind, q, want, ink.x0, ink.x1 - 1, ink.y0, ink.y1 - 1);
                }
            }
    check("R.", words, "a Q readout on every cut at every Q (%d scenes) shows its word or N/A in EQ_FACE_MID in the band's colour, the unit Q (%d wrong)", 32, bad);
    check("R.", rows, "those words: ink rows 62..77 on the top row and 180..195 on the bottom row, left ink at x 22 or right ink ending at 458");
    {
        static const u32 K[4] = { EQ_HP24, EQ_BELL, EQ_BELL, EQ_HSHELF };
        paint(page_read(K, 0, EQ_READ_Q, EQ_GAIN_ZERO, 3));
        Ink ink = ink_of(0, PART_NUMERAL);
        bool one_mask_each = ink.masks == 7 && ink.boxes == 0;
        check("R.", one_mask_each, "blue HP 24 at Q 3 reads EXTREME: 7 masks (%d), ink columns %d..%d, rows %d..%d", ink.masks, ink.x0, ink.x1 - 1, ink.y0, ink.y1 - 1);
        static const u32 L[4] = { EQ_LSHELF, EQ_BELL, EQ_BELL, EQ_LP6 };
        paint(page_read(L, 3, EQ_READ_Q, EQ_GAIN_ZERO, 1));
        bool na = corner_in_face(3, "LP 6", EQ_BAND_INK[3], EQ_FACE_MID, "N/A", EQ_BAND_INK[3], "Q", EQ_BAND_INK[3]);
        check("R.", na, "red LP 6 with a Q readout reads N/A in EQ_FACE_MID in red with the unit Q: %s", na ? "yes" : "NO");
    }
    // R. a type readout: the label lit (#ECECE6 with a 1 px underline in the band's colour), the numeral still the frequency.
    static const u32 TK[4] = { EQ_LSHELF, EQ_BPASS, EQ_BELL, EQ_HSHELF };
    paint(page_read(TK, 1, EQ_READ_TYPE, EQ_GAIN_ZERO, 1));
    bool lit = corner_is(1, "BAND PASS", EQ_NUMERAL_INK, "494", EQ_NUMERAL_INK, "HZ", EQ_UNIT_INK);
    Call under = { 0, 0, 0, 0, 0, 0 };
    int n = boxes_in(1, &under);
    int w = eq_ink_right(EQ_FACE_LABEL, "BAND PASS") - eq_ink_left(EQ_FACE_LABEL, "BAND PASS");
    bool line = n == 1 && under.x == (int)EQ_LEFT_X && under.w == w && under.h == 1 && under.y == 154 && under.colour == EQ_BAND_INK[1];
    check("R.", lit, "ochre BAND PASS with a type readout: label in #ECECE6, numeral \"494\" in #ECECE6, unit HZ in #5A5A55: %s", lit ? "yes" : "NO");
    check("R.", line, "its underline: %d box, x %d, w %d (the label's ink %d), h %d, row %d (want 154), in the band's colour", n, under.x, under.w, w, under.h, under.y);
    static const char* const REST_LABEL[4] = { "LOW SHELF", "BAND PASS", "BELL", "HIGH SHELF" };
    static const char* const REST_NUMERAL[4] = { "101", "494", "2", "7.9" };
    bool t_dim = others_dimmed(1, REST_LABEL, REST_NUMERAL, UNIT);
    check("R.", t_dim, "the other three numerals are dimmed by a type readout too: %s", t_dim ? "yes" : "NO");
    static const u32 TG[4] = { EQ_LSHELF, EQ_BELL, EQ_NOTCH, EQ_HSHELF };
    paint(page_read(TG, 2, EQ_READ_TYPE, EQ_GAIN_ZERO, 1));
    n = boxes_in(2, &under);
    w = eq_ink_right(EQ_FACE_LABEL, "NOTCH") - eq_ink_left(EQ_FACE_LABEL, "NOTCH");
    check("R.", n == 1 && under.x + under.w == (int)EQ_RIGHT_X && under.w == w && under.y == 36 && under.h == 1 && under.colour == EQ_BAND_INK[2],
          "grey NOTCH (top right) with a type readout: its underline ends at 458 (%d), is %d wide (the label's ink %d), on row %d (want 36)", under.x + under.w, under.w, w, under.y);
    // Without a type readout no corner has a box.
    paint(page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1));
    check("R.", boxes_in(0, 0) + boxes_in(1, 0) + boxes_in(2, 0) + boxes_in(3, 0) == 0, "a gain readout draws no underline");
    // Two corners with readouts at once: each shows its own, the other two dim.
    EqPageIn two = page_read(KIND_FIRST, 0, EQ_READ_GAIN, 36, 1);
    two.band[3].readout = EQ_READ_Q;
    two.band[3].q = 2;
    paint(two);
    bool both = corner_is(0, "LOW SHELF", EQ_BAND_INK[0], "+6.0", EQ_BAND_INK[0], "DB", EQ_BAND_INK[0]) &&
                corner_is(3, "HIGH SHELF", EQ_BAND_INK[3], "1", EQ_BAND_INK[3], "Q", EQ_BAND_INK[3]) &&
                corner_is(1, "BELL", EQ_BAND_INK[1], "494", EQ_DIM_INK, "HZ", EQ_UNIT_INK) &&
                corner_is(2, "BELL", EQ_BAND_INK[2], "2", EQ_DIM_INK, "KHZ", EQ_UNIT_INK);
    check("R.", both, "two readouts at once (blue gain, red Q): each shows its own, the other two numerals dim: %s", both ? "yes" : "NO");

    // R. encoding: every numeric Q text and every gain text in the BIG face, the words and N/A in the MID face.
    bool numeric = true, mid = true;
    for (u32 k = 1; k < (u32)EQ_KINDS; ++k)
        for (u32 q = 0; q < 4u; ++q) {
            const char* t = eq_q_text(k, q);
            const EqFace& face = is_cut(k) ? EQ_FACE_MID : EQ_FACE_BIG;
            for (const char* c = t; *c; ++c) if (!eq_glyph(face, *c)) { (is_cut(k) ? mid : numeric) = false; std::printf("   no glyph for '%c' of \"%s\"\n", *c, t); }
        }
    check("R.", numeric && mid, "every numeric Q text is covered by the BIG face, FLAT, MILD, STRONG, EXTREME and N/A by the MID face");
    check("R.", EQ_FACE_MID.cap == EQ_MID_CAP && EQ_MID_CAP == 16 && sizeof EQ_COVER <= 20000u,
          "the MID face has cap %d (want 16); EQ_COVER is %u bytes (at most 20000)", (int)EQ_MID_CAP, (unsigned)sizeof EQ_COVER);

    // A. every readout each band can show, with its offered kinds: nothing meets, nothing leaves its quadrant or enters Phase 7's area.
    u32 widest_kind[4];
    int wide_step[4];
    char text[12];
    for (u32 b = 0; b < 4u; ++b) {
        int most = -1, ww = -1;
        for (u32 k = 0; k < OFFERED[b]; ++k) {
            const char* t = eq_kind_name(OFFERS[b][k]);
            int wd = eq_ink_right(EQ_FACE_LABEL, t) - eq_ink_left(EQ_FACE_LABEL, t);
            if (wd > most) { most = wd; widest_kind[b] = OFFERS[b][k]; }
        }
        wide_step[b] = (int)STEP_LEAST[b];
        for (int s = (int)STEP_LEAST[b]; s <= (int)STEP_MOST[b]; ++s) {
            const char* t = numeral_of(text, s, b);
            int wd = eq_ink_right(EQ_FACE_BIG, t) - eq_ink_left(EQ_FACE_BIG, t);
            if (wd > ww) { ww = wd; wide_step[b] = s; }
        }
    }
    for (u32 b = 0; b < 4u; ++b) {
        int scenes = 0, faults = 0;
        for (u32 k = 0; k < OFFERED[b]; ++k) {
            static const u32 WHAT[3] = { EQ_READ_GAIN, EQ_READ_Q, EQ_READ_TYPE };
            for (int r = 0; r < 3; ++r)
                for (u32 v = 0; v < 5u; ++v) {          // gain 0 and 48 for a gain readout, Q 0 to 3 otherwise; type once
                    if (r == 2 && v > 0u) break;
                    if (r == 1 && v > 3u) break;
                    if (r == 0 && v > 1u) break;
                    EqCornerIn in[4];
                    for (u32 o = 0; o < 4u; ++o) {
                        in[o].kind = widest_kind[o]; in[o].q = 1; in[o].gain = EQ_GAIN_ZERO; in[o].off = 0; in[o].heard = 1; in[o].readout = 0;
                        in[o].hz = eq_hz_of((u32)wide_step[o]);
                    }
                    in[b].kind = OFFERS[b][k];
                    in[b].readout = WHAT[r];
                    in[b].gain = r == 0 ? (v ? (u32)EQ_GAINS - 1u : 0u) : (u32)EQ_GAIN_ZERO;
                    in[b].q = r == 1 ? v : 1u;
                    faults += scene_faults(in);
                    ++scenes;
                }
        }
        check("A.", faults == 0, "%s with each of its %u kinds showing each readout (gain -12.0 and +12.0, Q 0 to 3, type): %d scenes, %d faults",
              CORNER[b], (unsigned)OFFERED[b], scenes, faults);
    }
    // All four corners at their widest readout at once: EXTREME on blue and red, -12.0 on the middle two, labels lit.
    {
        EqCornerIn in[4];
        static const u32 K[4] = { EQ_HP36, EQ_BELL, EQ_HSHELF, EQ_LP36 };
        for (u32 o = 0; o < 4u; ++o) {
            in[o].kind = K[o]; in[o].q = 3; in[o].gain = 0; in[o].off = 0; in[o].heard = 1; in[o].hz = eq_hz_of((u32)wide_step[o]);
            in[o].readout = (o == 1u || o == 2u) ? (u32)EQ_READ_GAIN : (u32)EQ_READ_Q;
        }
        int faults = scene_faults(in);
        in[1].readout = EQ_READ_TYPE; in[2].readout = EQ_READ_TYPE;
        faults += scene_faults(in);
        check("A.", faults == 0, "all four corners at their widest readouts at once (EXTREME on blue and red, -12.0, then lit labels): %d faults", faults);
    }
}

// ---------------------------------------------------------------- the animals

// S. end to end. One band alone: its kind, frequency step and gain set on the filter, run by eq_block on a sine of a quarter of
// full scale; its change of the sound is measured inside eq_block and handed over by eq_meter_hand as the pack's eq_process
// does; every 17 ms of sound a frame: eq_react_step with the words handed over, and eq_animals_fill (the function the pack's
// paint() calls) into the animals, painted over the page. Nothing here copies eq.cpp: the pack's glue (decoding its words, the
// hand-over, the call sites) is only seen on the unit. With `alone` the other three animals are hidden after the fill, so the
// masks in the middle of the page are this band's.
// With `index` not 0 the band's kind is its place `index` in its list of kinds, reached by one press+turn step from place 0 at the
// start of the run (eq_react_turn, as take_gestures calls it): the new animal pops in for 210 ms, which is no part of the loop
// (left_rest_ms looks at the loop's poses only). any_peak_*: the first peak pose of any strength and whether ink stood in the box then.
struct EndToEnd {
    int hand_ms, left_rest_ms, peak_ms, frames, rest_frames, ink_found, outside, any_peak_ms, any_ink;
    u32 first_word, first_strength, most_word, peak_pose, animal_seen, any_peak_pose;
};

static void end_to_end(u32 band, u32 kind, int step, double hz, u32 gain, int x_lo, int x_hi, bool alone, EndToEnd& out, u32 index = 0) {
    static Eq e;
    EqSet set[4] = { { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
    set[band].step = (u32)step; set[band].kind = kind; set[band].q = 1; set[band].gain = gain;
    volatile u32 lv[4] = { 0, 0, 0, 0 };
    EqReactAll react;
    eq_react_clear(react);
    out.hand_ms = out.left_rest_ms = out.peak_ms = out.any_peak_ms = -1;
    out.frames = out.rest_frames = out.ink_found = out.outside = out.any_ink = 0;
    out.first_word = out.first_strength = out.most_word = 0;
    out.peak_pose = out.any_peak_pose = 0;
    u32 idx[4] = { 0, 0, 0, 0 };
    idx[band] = index;
    if (index) {                                         // one press+turn step from place 0, at the start of the run
        eq_react_kind(react, band, 0, 1000, 0);
        eq_react_turn(react, band, 0, index, 1, 1000);
    }
    out.animal_seen = (u32)EQ_ANIMALS;
    const double rate = 44100.0;
    const u32 blocks = (u32)(1.2 * rate / 64.0);
    u32 next_ms = 1000;
    static const int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    for (u32 blk = 0; blk < blocks; ++blk) {
        int l[64], r[64];
        for (u32 i = 0; i < 64u; ++i) {
            double t = (double)(blk * 64u + i) / rate;
            l[i] = r[i] = (int)std::lround(0.25 * std::sin(2.0 * M_PI * hz * t) * 2147483648.0);
        }
        eq_block(e, l, r, 64, set, blk == 0);
        u32 handed = eq_meter_hand(e, lv);
        u32 now = 1000u + (u32)((double)(blk + 1) * 64.0 * 1000.0 / rate);
        if (handed && out.hand_ms < 0 && lv[band] != 0) {
            out.hand_ms = (int)now;
            out.first_word = lv[band];
            out.first_strength = eq_strength(lv[band]);
        }
        while (now >= next_ms) {                         // a frame of the unit's display
            EqReactIn in[4];
            for (u32 b = 0; b < 4u; ++b) { in[b].word = lv[b]; in[b].kind = b == band ? kind : (u32)EQ_OFF; in[b].gain = gain; in[b].off = 0; }
            for (u32 b = 0; b < 4u; ++b) eq_react_kind(react, b, idx[b], next_ms, 0);     // the frame's quiet sighting
            eq_react_step(react, in, next_ms);
            EqPageIn page = page_at(steps, 0);
            page.band[band].kind = kind; page.band[band].q = 1; page.band[band].gain = gain;
            EqAnimalsIn anim;
            eq_animals_fill(anim, page, idx, react, next_ms);
            if (alone) for (u32 b = 0; b < 4u; ++b) if (b != band) anim.band[b].hidden = 1;
            paint_scene(page, anim);
            ++out.frames;
            if (lv[band] > out.most_word) out.most_word = lv[band];
            u32 pose = anim.band[band].pose;
            out.animal_seen = anim.band[band].animal;
            if (pose == (u32)EQ_POSE_REST) ++out.rest_frames;
            else if (pose < (u32)EQ_POSE_POP && out.left_rest_ms < 0) out.left_rest_ms = (int)next_ms;
            if (pose >= (u32)EQ_POSE_LOOP + 3u && pose <= (u32)EQ_POSE_LOOP + 5u && out.any_peak_ms < 0) {    // a peak pose, any strength
                out.any_peak_ms = (int)next_ms;
                out.any_peak_pose = pose;
                for (int i = 0; i < sink.count; ++i) {
                    const Call& c = sink.calls[i];
                    if (!c.is_box && c.colour == EQ_NUMERAL_INK && c.x >= x_lo && c.x + c.w - 1 <= x_hi && c.y + c.h <= (int)EQ_GROUND_Y) out.any_ink = 1;
                }
            }
            if (alone)
                for (int i = 0; i < sink.count; ++i) {   // every mask in the middle of the page is this animal's
                    const Call& c = sink.calls[i];
                    if (!c.is_box && c.x >= 124 && c.x < 368 && (c.x < x_lo || c.x + c.w - 1 > x_hi)) ++out.outside;
                }
            if (pose == (u32)EQ_POSE_LOOP + 3u + 2u && out.peak_ms < 0) {   // peak, strength 3
                out.peak_ms = (int)next_ms;
                out.peak_pose = pose;
                for (int i = 0; i < sink.count; ++i) {
                    const Call& c = sink.calls[i];
                    if (!c.is_box && c.colour == EQ_NUMERAL_INK && c.x >= x_lo && c.x + c.w - 1 <= x_hi && c.y + c.h <= (int)EQ_GROUND_Y) out.ink_found = 1;
                }
            }
            next_ms += 17u;
        }
    }
}

static void checks_animals() {
    EndToEnd boosted, flat;
    end_to_end(0, EQ_LSHELF, 56, 101.0, 48, 140, 204, false, boosted);
    end_to_end(0, EQ_LSHELF, 56, 101.0, EQ_GAIN_ZERO, 140, 204, false, flat);
    bool ok = boosted.animal_seen == (u32)EQ_WHALE && boosted.hand_ms > 0 && boosted.first_word > (u32)EQ_T3 && boosted.first_strength == 3u &&
              boosted.left_rest_ms > 0 && boosted.left_rest_ms - boosted.hand_ms <= 2 * (int)EQ_TICK_MS && boosted.peak_ms > 0 && boosted.ink_found &&
              flat.most_word == 0 && flat.rest_frames == flat.frames && flat.frames > 0 && flat.hand_ms < 0;
    check("S. end to end", ok,
          "+12 dB low shelf, sine 0.25 FS at 101 Hz: first hand-over at %d ms word %u (EQ_T3 %u) strength %u, whale left rest at %d ms, "
          "pose %u (peak, strength 3) at %d ms with ink in x 140 to 204 above row 160: %s; at 0 dB: most word %u, %d of %d frames in rest",
          boosted.hand_ms, boosted.first_word, (u32)EQ_T3, boosted.first_strength, boosted.left_rest_ms, boosted.peak_pose, boosted.peak_ms,
          boosted.ink_found ? "yes" : "no", flat.most_word, flat.rest_frames, flat.frames);
    // Ochre's bell, step 111 (494 Hz), +12 dB: the roster's tiger, at x 228, out of its rest within two ticks of the first hand-over.
    EndToEnd tiger, tiger_flat;
    end_to_end(1, EQ_BELL, 111, 494.0, 48, 196, 260, true, tiger);
    end_to_end(1, EQ_BELL, 111, 494.0, EQ_GAIN_ZERO, 196, 260, true, tiger_flat);
    bool tok = tiger.animal_seen == (u32)EQ_TIGER && tiger.hand_ms > 0 && tiger.first_strength == 3u && tiger.left_rest_ms > 0 &&
               tiger.left_rest_ms - tiger.hand_ms <= 2 * (int)EQ_TICK_MS && tiger.peak_ms > 0 && tiger.ink_found && tiger.outside == 0 &&
               tiger_flat.rest_frames == tiger_flat.frames && tiger_flat.hand_ms < 0;
    check("S. end to end, tiger:", tok,
          "+12 dB bell at 494 Hz on a sine of 0.25 FS: ochre's animal is %s (want tiger), first hand-over at %d ms word %u strength %u, "
          "out of rest at %d ms, pose %u (peak, strength 3) at %d ms with ink in x 196 to 260: %s, %d masks outside that in the middle of the page; "
          "at 0 dB %d of %d frames in rest",
          tiger.animal_seen < (u32)EQ_ANIMALS ? EQ_ANIMAL_NAMES[tiger.animal_seen] : "none", tiger.hand_ms, tiger.first_word, tiger.first_strength,
          tiger.left_rest_ms, tiger.peak_pose, tiger.peak_ms, tiger.ink_found ? "yes" : "no", tiger.outside, tiger_flat.rest_frames, tiger_flat.frames);
    // Blue's press+turn from LOW SHELF to HP 6 (place 1), a sine of 0.25 FS at 101 Hz below the corner at step 111 (494 Hz): the band
    // removes most of it (D-06: an HP band moves with what it removes). The elephant arrives with the pop, then trumpets at x 172.
    EndToEnd ele;
    end_to_end(0, EQ_HP6, 111, 101.0, EQ_GAIN_ZERO, 140, 204, true, ele, 1);
    bool eok = ele.animal_seen == (u32)EQ_ELEPHANT && ele.hand_ms > 0 && ele.first_strength >= 2u && ele.left_rest_ms > 0 &&
               ele.left_rest_ms - ele.hand_ms <= 2 * (int)EQ_TICK_MS && ele.any_peak_ms > 0 && ele.any_ink && ele.outside == 0;
    check("S. end to end, elephant:", eok,
          "press+turn from LOW SHELF to HP 6, a sine of 0.25 FS at 101 Hz under the corner (494 Hz): blue's animal is %s (want elephant), first hand-over at %d ms word %u "
          "strength %u, out of rest at %d ms (%d ms later, at most %d), pose %u (a peak) at %d ms with ink in x 140 to 204 above row 160: %s, %d masks outside x 140 to 204 in the middle of the page",
          ele.animal_seen < (u32)EQ_ANIMALS ? EQ_ANIMAL_NAMES[ele.animal_seen] : "none", ele.hand_ms, ele.first_word, ele.first_strength, ele.left_rest_ms,
          ele.left_rest_ms - ele.hand_ms, 2 * (int)EQ_TICK_MS, ele.any_peak_pose, ele.any_peak_ms, ele.any_ink ? "yes" : "no", ele.outside);
    // Grey's press+turn from BELL to NOTCH (place 1), step 159 (1.98 kHz), a sine of 0.25 FS at that step's frequency: the notch removes it
    // (D-06: a notch moves with what it removes). The hedgehog arrives with the pop, then bristles at x 282.
    EndToEnd hog;
    end_to_end(2, EQ_NOTCH, 159, (double)eq_hz_of(159), EQ_GAIN_ZERO, 250, 314, true, hog, 1);
    bool hok = hog.animal_seen == (u32)EQ_HEDGEHOG && hog.hand_ms > 0 && hog.left_rest_ms > 0 &&
               hog.left_rest_ms - hog.hand_ms <= 2 * (int)EQ_TICK_MS && hog.any_peak_ms > 0 && hog.any_ink && hog.outside == 0;
    check("S. end to end, hedgehog:", hok,
          "press+turn from BELL to NOTCH, step 159 (%u Hz), a sine of 0.25 FS at that frequency: grey's animal is %s (want hedgehog), first hand-over at %d ms word %u "
          "strength %u, out of rest at %d ms (%d ms later, at most %d), pose %u (a peak) at %d ms with ink in x 250 to 314 above row 160: %s, %d masks outside x 250 to 314 in the middle of the page",
          eq_hz_of(159), hog.animal_seen < (u32)EQ_ANIMALS ? EQ_ANIMAL_NAMES[hog.animal_seen] : "none", hog.hand_ms, hog.first_word, hog.first_strength, hog.left_rest_ms,
          hog.left_rest_ms - hog.hand_ms, 2 * (int)EQ_TICK_MS, hog.any_peak_pose, hog.any_peak_ms, hog.any_ink ? "yes" : "no", hog.outside);
}

// K. the roster (ANIM-02, D-01, D-02): the animal each kind of each band gets, checked against a rule written here by kind, so the
// table's order is checked against the order of OFFERS.
static u32 animal_for_kind(u32 band, u32 kind) {
    bool hp = kind >= (u32)EQ_HP6 && kind <= (u32)EQ_HP36, lp = kind >= (u32)EQ_LP6 && kind <= (u32)EQ_LP36;
    switch (band) {
    case 0: return kind == (u32)EQ_LSHELF ? (u32)EQ_WHALE : hp ? (u32)EQ_ELEPHANT : kind == (u32)EQ_NOTCH ? (u32)EQ_RHINO : (u32)EQ_ANIMALS;
    case 1: return kind == (u32)EQ_BELL ? (u32)EQ_TIGER : kind == (u32)EQ_NOTCH ? (u32)EQ_ZEBRA : kind == (u32)EQ_BPASS ? (u32)EQ_LION :
                   kind == (u32)EQ_LSHELF ? (u32)EQ_BEAR : (u32)EQ_ANIMALS;
    case 2: return kind == (u32)EQ_BELL ? (u32)EQ_RABBIT : kind == (u32)EQ_NOTCH ? (u32)EQ_HEDGEHOG : kind == (u32)EQ_BPASS ? (u32)EQ_CAT :
                   kind == (u32)EQ_HSHELF ? (u32)EQ_SQUIRREL : (u32)EQ_ANIMALS;
    default: return kind == (u32)EQ_HSHELF ? (u32)EQ_BIRD : lp ? (u32)EQ_BAT : kind == (u32)EQ_NOTCH ? (u32)EQ_BUTTERFLY : (u32)EQ_ANIMALS;
    }
}

static const char* name_of(u32 animal) { return animal < (u32)EQ_ANIMALS ? EQ_ANIMAL_NAMES[animal] : "none"; }

static void checks_roster() {
    static const char* const BAND[4] = { "blue", "ochre", "grey", "red" };
    for (u32 b = 0; b < 4u; ++b) {
        u32 wrong = 0;
        char names[96] = "";
        for (u32 k = 0; k < OFFERED[b]; ++k) {
            u32 want = animal_for_kind(b, OFFERS[b][k]), got = eq_animal_of(b, k);
            if (got != want || want >= (u32)EQ_ANIMALS) ++wrong;
            std::snprintf(names + std::strlen(names), sizeof names - std::strlen(names), "%s%s", k ? ", " : "", name_of(got));
        }
        check("K.", wrong == 0, "%s's %u kinds in OFFERS' order give %s: %u wrong", BAND[b], (unsigned)OFFERED[b], names, wrong);
    }
    check("K.", eq_animal_of(2, 4) == (u32)EQ_RABBIT && eq_animal_of(2, 5) == (u32)EQ_RABBIT && eq_animal_of(1, 4) == (u32)EQ_TIGER &&
                eq_animal_of(1, 5) == (u32)EQ_TIGER && eq_animal_of(0, 6) == (u32)EQ_WHALE && eq_animal_of(3, 200) == (u32)EQ_BIRD,
          "a place never offered (grey and ochre 4 and 5, any index above 5) names the band's main animal");
    check("K.", eq_animal_of(0, 1) == eq_animal_of(0, 2) && eq_animal_of(0, 2) == eq_animal_of(0, 3) && eq_animal_of(0, 3) == eq_animal_of(0, 4) &&
                eq_animal_of(3, 1) == eq_animal_of(3, 2) && eq_animal_of(3, 2) == eq_animal_of(3, 3) && eq_animal_of(3, 3) == eq_animal_of(3, 4),
          "the four HP kinds give one animal (%s) and the four LP kinds one (%s), whatever the slope (D-02)", name_of(eq_animal_of(0, 1)), name_of(eq_animal_of(3, 1)));
    check("K.", eq_animal_of(0, 0) != eq_animal_of(0, 1) && eq_animal_of(3, 0) != eq_animal_of(3, 1) && eq_animal_of(0, 1) == eq_animal_of(0, 2) &&
                eq_animal_of(3, 1) == eq_animal_of(3, 2),
          "a step from place 0 to 1 changes blue's and red's animal, a step from 1 to 2 does not");
    static const u32 index[4] = { 1, 2, 3, 5 };
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    EqPageIn page = page_at(steps, 0);
    EqReactAll react;
    eq_react_clear(react);
    EqAnimalsIn anim;
    eq_animals_fill(anim, page, index, react, 0);
    check("K.", anim.band[0].animal == (u32)EQ_ELEPHANT && anim.band[1].animal == (u32)EQ_LION && anim.band[2].animal == (u32)EQ_SQUIRREL &&
                anim.band[3].animal == (u32)EQ_BUTTERFLY,
          "eq_animals_fill with the places 1, 2, 3, 5 names the %s, the %s, the %s and the %s (it reads the index, not a kind of its own)",
          name_of(anim.band[0].animal), name_of(anim.band[1].animal), name_of(anim.band[2].animal), name_of(anim.band[3].animal));
}

// The generated animals. A box is inclusive at both ends.
struct Box { int x0, y0, x1, y1; };

static bool sprite_box(unsigned short id, int ax, int ay, Box& b) {
    if (id == (unsigned short)EQ_SPRITE_NONE) return false;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[id];
    b.x0 = ax + (int)sp.dx;
    b.y0 = ay + (int)sp.dy;
    b.x1 = b.x0 + (int)sp.w - 1;
    b.y1 = b.y0 + (int)sp.h - 1;
    return true;
}

static const EqPose& pose_of(u32 animal, u32 q) { return EQ_ANIMAL_POSES[animal * (u32)EQ_POSES + q]; }
static bool drawn(u32 animal);
static bool ink_box(u32 animal, u32 q, Box& b);

// Whether the last painted scene holds the mask of `animal`'s ink in pose `q` at its band's spot (its sprite's box, as the paint call gets it).
static bool ink_painted(u32 animal, u32 q) {
    Box want;
    if (!ink_box(animal, q, want)) return false;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!c.is_box && c.x == want.x0 && c.y == want.y0 && c.w == want.x1 - want.x0 + 1 && c.h == want.y1 - want.y0 + 1) return true;
    }
    return false;
}
static bool drawn(u32 animal) { return pose_of(animal, (u32)EQ_POSE_REST).ink != (unsigned short)EQ_SPRITE_NONE; }

// The box of one pose's ink (a pose's dy included) with the animal at its band's spot.
static bool ink_box(u32 animal, u32 q, Box& b) {
    const EqPose& p = pose_of(animal, q);
    return sprite_box(p.ink, EQ_SPOT_X[EQ_ANIMAL_BAND[animal]], EQ_ANIMAL_FOOT_Y[animal] + (int)p.dy, b);
}

// K.: what each kind of blue and ochre paints, through eq_animals_fill and the painted page (the roster's animals are drawn here).
static void checks_roster_painted() {
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    EqReactAll react;
    eq_react_clear(react);
    EqAnimalsIn anim;
    // K.: blue's notch paints the rhino and ochre's notch the zebra, through eq_animals_fill and the painted page.
    static const u32 NOTCHES[4] = { EQ_NOTCH, EQ_NOTCH, EQ_BELL, EQ_HSHELF };
    static const u32 notch_index[4] = { 5, 1, 0, 0 };
    EqPageIn notch_page = page_kinds(NOTCHES, steps, 0);
    eq_animals_fill(anim, notch_page, notch_index, react, 0);
    paint_scene(notch_page, anim);
    check("K.", anim.band[0].animal == (u32)EQ_RHINO && anim.band[1].animal == (u32)EQ_ZEBRA && ink_painted((u32)EQ_RHINO, (u32)EQ_POSE_REST) && ink_painted((u32)EQ_ZEBRA, (u32)EQ_POSE_REST),
          "blue's notch paints the %s and ochre's notch the %s (each REST ink mask at its place on the painted page: %s, %s)", name_of(anim.band[0].animal), name_of(anim.band[1].animal),
          ink_painted((u32)EQ_RHINO, (u32)EQ_POSE_REST) ? "yes" : "NO", ink_painted((u32)EQ_ZEBRA, (u32)EQ_POSE_REST) ? "yes" : "NO");
}

// S. NAME: for every animal whose REST pose has an ink sprite: the checks of ANIM-01 and ANIM-02 that need no more than the table.
static void checks_drawn() {
    for (u32 animal = 0; animal < (u32)EQ_ANIMALS; ++animal) {
        if (!drawn(animal)) continue;
        char label[24];
        std::snprintf(label, sizeof label, "S. %s:", EQ_ANIMAL_NAMES[animal]);
        const u32 band = EQ_ANIMAL_BAND[animal];
        const int ax = EQ_SPOT_X[band], foot = EQ_ANIMAL_FOOT_Y[animal];
        int ink_poses = 0, accent_poses = 0, over = 0, outside = 0;
        for (u32 q = 0; q < (u32)EQ_POSES; ++q) {
            const EqPose& p = pose_of(animal, q);
            if (q <= 9u && p.ink != (unsigned short)EQ_SPRITE_NONE) ++ink_poses;
            if (q <= 9u && p.accent != (unsigned short)EQ_SPRITE_NONE) ++accent_poses;
            unsigned short ids[3] = { p.ink, p.accent, p.shadow };
            for (int k = 0; k < 3; ++k) {
                Box b;
                if (!sprite_box(ids[k], ax, foot + (int)p.dy, b)) continue;
                if (k < 2 && b.y1 >= (int)EQ_GROUND_Y) ++over;                    // ink or accent on the dashes' row or under it
                if (b.x0 < 124 || b.x1 > 367 || b.y0 < 60 || b.y1 > 161) ++outside;   // a shadow may reach row 161
            }
        }
        check(label, ink_poses == 10 && accent_poses >= 1, "REST and poses 1 to 9 each have an ink sprite (%d of 10) and %d of them an accent sprite", ink_poses, accent_poses);
        Box rest;
        bool have = ink_box(animal, (u32)EQ_POSE_REST, rest);
        if (EQ_ANIMAL_BAND[animal] == 3u && have && foot == 108) {
            check(label, true, "a flier: its anchor row is %d (the bird's height on board O)", foot);
        } else {
            check(label, have && rest.y1 == (int)EQ_GROUND_Y - 1 && foot == (int)EQ_GROUND_Y - 1, "the REST ink's lowest row is %d and its anchor row %d (the dashes are on row %d)", have ? rest.y1 : -1, foot, (int)EQ_GROUND_Y);
        }
        check(label, over == 0, "no ink or accent of any pose reaches row %d or lower (%d sprites do)", (int)EQ_GROUND_Y, over);
        check(label, outside == 0, "every mask of every pose lies within x 124 to 367 and y 60 to 161 (%d do not)", outside);
        // D-16: the squash is REST at 1.15 times the width and 0.75 of the height about the feet, the overshoot 0.92 by 1.12; a ground animal's
        // feet stay on row 159 in both (a flier's box moves about its anchor).
        Box sq, ov;
        bool pops = ink_box(animal, (u32)EQ_POSE_POP, sq) && ink_box(animal, (u32)EQ_POSE_POP + 1u, ov) && have;
        int rw = rest.x1 - rest.x0 + 1, rh = rest.y1 - rest.y0 + 1;
        int sw = sq.x1 - sq.x0 + 1, sh = sq.y1 - sq.y0 + 1, ow = ov.x1 - ov.x0 + 1, oh = ov.y1 - ov.y0 + 1;
        bool foot_ok = flier(animal) || (sq.y1 == (int)EQ_GROUND_Y - 1 && ov.y1 == (int)EQ_GROUND_Y - 1);
        check(label, pops && foot_ok && sw > rw && sh < rh && ow < rw && oh > rh,
              "the squash is wider and lower than REST (%d x %d against %d x %d), the overshoot narrower and taller (%d x %d), the feet on row 159 in both", sw, sh, rw, rh, ow, oh);
        u32 main_animal = (u32)EQ_ROSTER[band][0];
        if (animal != main_animal && drawn(main_animal)) {       // ANIM-02: the band's weight class
            Box m;
            ink_box(main_animal, (u32)EQ_POSE_REST, m);
            int w = rest.x1 - rest.x0 + 1, h = rest.y1 - rest.y0 + 1, mw = m.x1 - m.x0 + 1, mh = m.y1 - m.y0 + 1;
            bool class_ok = 10 * w >= 6 * mw && 10 * w <= 15 * mw && 10 * h >= 6 * mh && 10 * h <= 15 * mh;
            check(label, class_ok, "weight class: its REST ink box is %d x %d, its band's %s %d x %d (0.6 to 1.5 times)", w, h, EQ_ANIMAL_NAMES[main_animal], mw, mh);
        }
    }
}

// S. whale: and S. tiger: the parts of a drawing that are one animal's: what changes with the strength (D-09).
static void checks_whale() {
    const int ax = EQ_SPOT_X[0], foot = EQ_ANIMAL_FOOT_Y[EQ_WHALE];
    Box ink, belly;
    const EqPose& rest = pose_of((u32)EQ_WHALE, 0);
    bool have = sprite_box(rest.ink, ax, foot, ink) && sprite_box(rest.accent, ax, foot, belly);
    check("S. whale:", have && belly.x0 >= ink.x0 && belly.x1 <= ink.x1 && belly.y0 > ink.y0 && belly.y1 < ink.y1,
          "REST's accent is the belly lines only: its box x %d to %d, y %d to %d, inside the body's ink box x %d to %d, y %d to %d",
          have ? belly.x0 : 0, have ? belly.x1 : 0, have ? belly.y0 : 0, have ? belly.y1 : 0, have ? ink.x0 : 0, have ? ink.x1 : 0, have ? ink.y0 : 0, have ? ink.y1 : 0);
    int top[3] = { 0, 0, 0 };
    bool tall = true;
    for (u32 s = 0; s < 3u; ++s) {                       // PEAK at strength 1 to 3: poses 4, 5, 6
        const EqPose& p = pose_of((u32)EQ_WHALE, 4u + s);
        Box b;
        if (!sprite_box(p.accent, ax, foot + (int)p.dy, b)) { tall = false; continue; }
        top[s] = b.y0;
    }
    check("S. whale:", tall && top[2] < top[1] && top[1] < top[0],
          "PEAK's spray reaches higher with the strength: its top row is %d, %d, %d at strength 1, 2, 3", top[0], top[1], top[2]);
}

// One pixel of a sprite's cover as the paint call would get it (8-bit, or the 4-bit form unpacked: a level times 17).
static int cover_px(unsigned short id, int c, int r) {
    const EqSprite& sp = EQ_ANIMAL_SPRITES[id];
    unsigned idx = (unsigned)r * sp.w + (unsigned)c;
    if (EQ_ANIMAL_COVER_BITS == 8) return EQ_ANIMAL_COVER[sp.at + idx];
    unsigned char byte = EQ_ANIMAL_COVER[sp.at + idx / 2u];
    return (idx & 1u ? (byte & 15) : (byte >> 4)) * 17;
}

// The cover-weighted mean row of a pose's ink in the columns x_lo to x_hi (the page's x), in hundredths of a row: where the body
// and head are, apart from a tail that goes up.
static int mean_row(u32 animal, u32 q, int x_lo, int x_hi) {
    const EqPose& p = pose_of(animal, q);
    if (p.ink == (unsigned short)EQ_SPRITE_NONE) return -1;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[p.ink];
    int ax = EQ_SPOT_X[EQ_ANIMAL_BAND[animal]], ay = EQ_ANIMAL_FOOT_Y[animal] + (int)p.dy;
    long sum = 0, weight = 0;
    for (int r = 0; r < (int)sp.h; ++r)
        for (int c = 0; c < (int)sp.w; ++c) {
            int x = ax + (int)sp.dx + c;
            if (x < x_lo || x > x_hi) continue;
            int v = cover_px(p.ink, c, r);
            sum += (long)v * (ay + (int)sp.dy + r);
            weight += v;
        }
    return weight ? (int)(sum * 100 / weight) : -1;
}

static void checks_tiger() {
    int off_foot = 0;
    for (u32 q = 0; q <= 9u; ++q) {                      // the feet stay on row 159 in every pose: the body lowers, the legs bend
        Box b;
        if (!ink_box((u32)EQ_TIGER, q, b) || b.y1 != (int)EQ_GROUND_Y - 1) ++off_foot;
    }
    check("S. tiger:", off_foot == 0, "the ink's lowest row is 159 in every pose of REST and the loop (%d poses are not)", off_foot);
    int rest = mean_row((u32)EQ_TIGER, 0, 228 - 30, 228 + 10), peak[3], build[3];
    bool ok = rest > 0;
    for (u32 s = 0; s < 3u; ++s) {                       // the head and the body (not the tail, which goes up) go down with the crouch
        peak[s] = mean_row((u32)EQ_TIGER, 4u + s, 228 - 30, 228 + 10);
        build[s] = mean_row((u32)EQ_TIGER, 1u + s, 228 - 30, 228 + 10);
        ok = ok && peak[s] > 0 && build[s] > 0;
    }
    check("S. tiger:", ok && build[0] > rest && build[1] > build[0] && build[2] > build[1] && peak[0] > build[0] && peak[1] > peak[0] && peak[2] > peak[1] && peak[2] > build[2],
          "the crouch is deeper with the strength: the mean row of head and body ink is %d.%02d at REST, BUILD %d.%02d %d.%02d %d.%02d, PEAK %d.%02d %d.%02d %d.%02d (strength 1, 2, 3)",
          rest / 100, rest % 100, build[0] / 100, build[0] % 100, build[1] / 100, build[1] % 100, build[2] / 100, build[2] % 100,
          peak[0] / 100, peak[0] % 100, peak[1] / 100, peak[1] % 100, peak[2] / 100, peak[2] % 100);
}

static void checks_rabbit() {
    const int ax = EQ_SPOT_X[2];
    int dy[3], rx[3], top[3];
    bool ok = true, rows_ok = true, same_air = true;
    for (u32 s = 0; s < 3u; ++s) {                       // PEAK at strength 1 to 3: poses 4, 5, 6
        const EqPose& p = pose_of((u32)EQ_RABBIT, 4u + s);
        Box sh, ink;
        if (!sprite_box(p.shadow, ax, EQ_ANIMAL_FOOT_Y[EQ_RABBIT] + (int)p.dy, sh) || !sprite_box(p.ink, ax, EQ_ANIMAL_FOOT_Y[EQ_RABBIT] + (int)p.dy, ink)) { ok = false; continue; }
        dy[s] = (int)p.dy;
        rx[s] = sh.x1 - sh.x0 + 1;
        top[s] = ink.y0;
        if (sh.y0 < 158 || sh.y1 > 161) rows_ok = false;
        if (p.ink != pose_of((u32)EQ_RABBIT, 4u).ink) same_air = false;
    }
    check("S. rabbit:", ok && dy[0] < 0 && dy[1] < dy[0] && dy[2] < dy[1] && dy[0] >= -12 && dy[0] <= -8 && dy[1] >= -23 && dy[1] <= -19 && dy[2] >= -34 && dy[2] <= -30 && same_air,
          "PEAK hops higher with the strength: pose dy %d, %d, %d (about -10, -21, -32), one air body shared by the three (%s)", dy[0], dy[1], dy[2], same_air ? "yes" : "no");
    check("S. rabbit:", ok && rows_ok && rx[0] < rx[1] && rx[1] < rx[2],
          "PEAK's shadow is on the ground line's rows 158 to 161 only (%s) and wider with the strength: %d, %d, %d px", rows_ok ? "yes" : "NO", rx[0], rx[1], rx[2]);
    check("S. rabbit:", ok && top[2] >= 60, "the highest ink of the highest hop is row %d (at or below row 60)", top[2]);
    int dust[3];
    for (u32 s = 0; s < 3u; ++s) {                       // SETTLE: the accent is the ears' lines and 2, 3, 4 dust rings: more with the strength
        const EqPose& p = pose_of((u32)EQ_RABBIT, 7u + s);
        const EqSprite& sp = EQ_ANIMAL_SPRITES[p.accent];
        int sum = 0;
        for (int r = 0; r < (int)sp.h; ++r) for (int c = 0; c < (int)sp.w; ++c) sum += cover_px(p.accent, c, r);
        dust[s] = sum;
    }
    check("S. rabbit:", dust[0] < dust[1] && dust[1] < dust[2], "SETTLE's accent (ears' lines and dust rings) has more cover with the strength: %d, %d, %d", dust[0], dust[1], dust[2]);
}

static void checks_bird() {
    int cover[3], settle[3];
    for (u32 s = 0; s < 3u; ++s) {                       // the notes are the strength: the accent of PEAK and of SETTLE holds more with each
        for (int ph = 0; ph < 2; ++ph) {
            const EqPose& p = pose_of((u32)EQ_BIRD, (ph ? 7u : 4u) + s);
            const EqSprite& sp = EQ_ANIMAL_SPRITES[p.accent];
            int sum = 0;
            for (int r = 0; r < (int)sp.h; ++r) for (int c = 0; c < (int)sp.w; ++c) sum += cover_px(p.accent, c, r);
            (ph ? settle : cover)[s] = sum;
        }
    }
    check("S. bird:", cover[0] < cover[1] && cover[1] < cover[2] && settle[0] < settle[1] && settle[1] < settle[2],
          "more notes with the strength: the accent's cover at PEAK is %d, %d, %d and at SETTLE %d, %d, %d (strength 1, 2, 3)", cover[0], cover[1], cover[2], settle[0], settle[1], settle[2]);
}

// ---------------------------------------------------------------- the pop of a new animal (D-16): the rule is eq_react.h's

// One run of blue's pop, as eq.cpp's frame calls it: a frame every 10 ms from T - 100 to T + 500; at T the kind moves from the place
// `was` to the place `index`, either by eq_react_turn with `turns` press+turn steps (as take_gestures calls it) or, with `quiet`,
// by eq_react_kind with by_gesture 0 (what eq_frame's sighting does for a load, a reset, a hold or a page coming up); each frame
// the quiet sighting, eq_react_step with `word` for blue, and eq_animals_fill. `sighted`: the band's place was seen before T (else
// the first sighting is the move itself). A gain readout (`readout`) is on blue's corner from T + 20 to T + 40.
struct PopRun { u32 pose[4], animal_at_t, animal_end, readout_pose, after_readout_pose; int between_loop, later_loop, popping_end; };

static PopRun pop_run(u32 was, u32 index, int turns, u32 word, bool sighted, bool quiet, u32 readout) {
    static const u32 T = 5000;
    PopRun out;
    std::memset(&out, 0, sizeof out);
    EqReactAll r;
    eq_react_clear(r);
    EqReactIn in[4];
    for (u32 b = 0; b < 4u; ++b) { in[b].word = b == 0u ? word : 0u; in[b].kind = KIND_FIRST[b]; in[b].gain = EQ_GAIN_ZERO; in[b].off = 0; }
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    u32 idx[4] = { was, 0, 0, 0 };
    for (u32 ms = T - 100u; ms <= T + 500u; ms += 10u) {
        if (ms == T) {
            idx[0] = index;
            if (quiet) eq_react_kind(r, 0, index, ms, 0);
            else eq_react_turn(r, 0, was, index, turns, ms);
        }
        if (sighted || ms >= T) eq_react_kind(r, 0, idx[0], ms, 0);       // the frame's quiet sighting
        eq_react_step(r, in, ms);
        EqPageIn page = page_at(steps, 0);
        page.band[0].readout = (ms >= T + 20u && ms < T + 40u) ? readout : (u32)EQ_READ_NONE;
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, r, ms);
        u32 pose = anim.band[0].pose;
        if (ms == T) { out.pose[0] = pose; out.animal_at_t = anim.band[0].animal; }
        if (ms == T + 70u) out.pose[1] = pose;
        if (ms == T + 140u) out.pose[2] = pose;
        if (ms == T + 210u) out.pose[3] = pose;
        if (ms == T + 30u) out.readout_pose = pose;
        if (ms == T + 50u) out.after_readout_pose = pose;
        if (ms >= T && ms < T + 210u && pose >= (u32)EQ_POSE_LOOP && pose < (u32)EQ_POSE_POP) out.between_loop = 1;   // a loop pose inside the pop's time
        if (ms > T + 210u && pose >= (u32)EQ_POSE_LOOP && pose < (u32)EQ_POSE_POP) out.later_loop = 1;
        out.animal_end = anim.band[0].animal;
    }
    out.popping_end = (int)r.band[0].popping;
    return out;
}

static bool no_pop(const PopRun& p) {
    return p.pose[0] == (u32)EQ_POSE_REST && p.pose[1] == (u32)EQ_POSE_REST && p.pose[2] == (u32)EQ_POSE_REST && p.pose[3] == (u32)EQ_POSE_REST;
}

static void checks_pop() {
    const u32 strong = (u32)EQ_T2 + 1000000u;
    // F. pop: a press+turn step from place 0 to place 1 (LOW SHELF to HP 6: the whale to the elephant) at ms T gives the squash (pose 10),
    // the overshoot (11), the rest (0) at T, T + 70 and T + 140, and the loop begins again from rest at T + 210: no loop pose
    // before it though a strong sound plays under it, and one within the next 290 ms.
    PopRun pop = pop_run(0, 1, 1, strong, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", pop.pose[0] == (u32)EQ_POSE_POP && pop.pose[1] == (u32)EQ_POSE_POP + 1u && pop.pose[2] == (u32)EQ_POSE_REST && pop.pose[3] == (u32)EQ_POSE_REST &&
                         !pop.between_loop && pop.later_loop && pop.popping_end == 0 && pop.animal_at_t == (u32)EQ_ELEPHANT && pop.animal_end == (u32)EQ_ELEPHANT,
          "eq_react_turn(0 to 1, 1 turn): poses %u, %u, %u at T, T+70, T+140 (want 10, 11, 0) and %u at T+210 (rest), a loop pose inside the pop: %s, one after it: %s, "
          "the elephant from T on (%s), popping over at the end: %s",
          pop.pose[0], pop.pose[1], pop.pose[2], pop.pose[3], pop.between_loop ? "YES" : "no", pop.later_loop ? "yes" : "NO", name_of(pop.animal_at_t), pop.popping_end == 0 ? "yes" : "NO");
    // F. pop: with no sound the same run shows the same three frames, then rest.
    PopRun quiet_sound = pop_run(0, 1, 1, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", quiet_sound.pose[0] == (u32)EQ_POSE_POP && quiet_sound.pose[1] == (u32)EQ_POSE_POP + 1u && quiet_sound.pose[2] == (u32)EQ_POSE_REST && quiet_sound.pose[3] == (u32)EQ_POSE_REST &&
                         !quiet_sound.later_loop,
          "the same step on a silent band: poses %u, %u, %u, %u (10, 11, 0, 0) and no loop pose after it", quiet_sound.pose[0], quiet_sound.pose[1], quiet_sound.pose[2], quiet_sound.pose[3]);
    // F. pop: no pop without a press+turn: turns 0 (a load, a hold, the page coming up) swaps the animal at once and never pops.
    PopRun load = pop_run(0, 1, 0, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", no_pop(load) && load.animal_at_t == (u32)EQ_ELEPHANT, "eq_react_turn(0 to 1, no turn): no pop (poses %u, %u, %u, %u), the elephant at once (%s)",
          load.pose[0], load.pose[1], load.pose[2], load.pose[3], name_of(load.animal_at_t));
    // F. pop: a turn held at the end of the list (the index stays) never pops.
    PopRun held_end = pop_run(5, 5, 1, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", no_pop(held_end) && held_end.animal_end == (u32)EQ_RHINO && held_end.animal_at_t == (u32)EQ_RHINO, "eq_react_turn(5 to 5, 1 turn: held at the end): no pop (poses %u, %u, %u, %u)",
          held_end.pose[0], held_end.pose[1], held_end.pose[2], held_end.pose[3]);
    // F. pop: a shift+click's index 0 with turns 0 (the band's first settings, from place 2) gives no pop, and the animal is the whale.
    PopRun reset = pop_run(2, 0, 0, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", no_pop(reset) && reset.animal_at_t == (u32)EQ_WHALE, "eq_react_turn(2 to 0, no turn: a shift+click): no pop (poses %u, %u, %u, %u), the whale at once (%s)",
          reset.pose[0], reset.pose[1], reset.pose[2], reset.pose[3], name_of(reset.animal_at_t));
    // F. pop: eq_react_kind with by_gesture 0 (the frame's quiet sighting) never pops.
    PopRun sighting = pop_run(0, 1, 1, 0, true, true, (u32)EQ_READ_NONE);
    check("F. pop:", no_pop(sighting) && sighting.animal_at_t == (u32)EQ_ELEPHANT, "eq_react_kind(by_gesture 0) on a new index: no pop (poses %u, %u, %u, %u), the elephant at once",
          sighting.pose[0], sighting.pose[1], sighting.pose[2], sighting.pose[3]);
    // F. pop: the first sighting after eq_react_clear only records the index: no pop, even with a turn.
    PopRun first = pop_run(0, 1, 1, 0, false, false, (u32)EQ_READ_NONE);
    check("F. pop:", no_pop(first) && first.animal_at_t == (u32)EQ_ELEPHANT, "the first sighting after eq_react_clear (a step to place 1): no pop (poses %u, %u, %u, %u)", first.pose[0], first.pose[1], first.pose[2], first.pose[3]);
    // F. pop: HP 6 to HP 12 (place 1 to 2, one turn) pops too: the animal is the same elephant (RESEARCH OQ5).
    PopRun slope = pop_run(1, 2, 1, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", slope.pose[0] == (u32)EQ_POSE_POP && slope.pose[1] == (u32)EQ_POSE_POP + 1u && slope.pose[2] == (u32)EQ_POSE_REST && slope.animal_at_t == (u32)EQ_ELEPHANT,
          "HP 6 to HP 12 (place 1 to 2, one turn): poses %u, %u, %u (10, 11, 0) of the same %s", slope.pose[0], slope.pose[1], slope.pose[2], name_of(slope.animal_at_t));
    // F. pop: a step back down (place 1 to 0, one turn, the whale returns) pops as well.
    PopRun back = pop_run(1, 0, -1, 0, true, false, (u32)EQ_READ_NONE);
    check("F. pop:", back.pose[0] == (u32)EQ_POSE_POP && back.pose[1] == (u32)EQ_POSE_POP + 1u && back.animal_at_t == (u32)EQ_WHALE,
          "a step from place 1 back to 0 (the whale): poses %u, %u (10, 11) of the %s", back.pose[0], back.pose[1], name_of(back.animal_at_t));
    // F. pop: a gain readout on a low shelf during a pop gives BIG (it wins over the pop); the pop goes on under it.
    PopRun big = pop_run(1, 0, -1, 0, true, false, (u32)EQ_READ_GAIN);
    check("F. pop:", big.readout_pose == (u32)EQ_POSE_BIG && big.after_readout_pose == (u32)EQ_POSE_POP && big.pose[0] == (u32)EQ_POSE_POP,
          "a gain readout on the low shelf at T+30 during the pop: pose %u (BIG is %u), at T+50 without it %u (the squash, %u)", big.readout_pose, (u32)EQ_POSE_BIG, big.after_readout_pose, (u32)EQ_POSE_POP);
    // F. pop: the rule's popping flag is down by 210 ms and a frame at the same ms changes nothing.
    EqReactAll r;
    eq_react_clear(r);
    eq_react_kind(r, 2, 0, 100, 0);
    eq_react_turn(r, 2, 0, 1, 1, 200);
    bool up = r.band[2].popping == 1u && r.band[2].pop_at == 200u && r.band[2].phase == 0u && r.band[0].popping == 0u;
    EqReactIn in[4];
    for (u32 b = 0; b < 4u; ++b) { in[b].word = 0; in[b].kind = KIND_FIRST[b]; in[b].gain = EQ_GAIN_ZERO; in[b].off = 0; }
    eq_react_step(r, in, 200);
    eq_react_step(r, in, 409);
    bool still = r.band[2].popping == 1u;
    eq_react_step(r, in, 410);
    check("F. pop:", up && still && r.band[2].popping == 0u,
          "grey's pop is up at T (popping, pop_at 200, phase 0, no other band), still up at T+209 and over at T+210 (EQ_POP_MS %d a frame, three frames)", (int)EQ_POP_MS);
    // F. pop: the squash painted at blue's spot: the elephant's squash sprite is the mask at its place, with its lowest ink on row 159 and its box
    // wider and lower than REST's, the overshoot narrower and taller.
    {
        int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
        u32 idx[4] = { 1, 0, 0, 0 };
        EqReactAll rr;
        eq_react_clear(rr);
        eq_react_kind(rr, 0, 0, 100, 0);
        eq_react_turn(rr, 0, 0, 1, 1, 200);
        EqPageIn page = page_at(steps, 0);
        EqAnimalsIn anim;
        bool painted_both = true;
        Box rest_box, sq_box, ov_box;
        bool have = ink_box((u32)EQ_ELEPHANT, (u32)EQ_POSE_REST, rest_box);
        for (u32 q = 0; q < 2u; ++q) {
            eq_animals_fill(anim, page, idx, rr, 200u + 70u * q);
            paint_scene(page, anim);
            Box want;
            bool found = false;
            if (ink_box((u32)EQ_ELEPHANT, (u32)EQ_POSE_POP + q, want) && anim.band[0].animal == (u32)EQ_ELEPHANT && anim.band[0].pose == (u32)EQ_POSE_POP + q)
                for (int i = 0; i < sink.count; ++i) { const Call& c = sink.calls[i]; if (!c.is_box && c.x == want.x0 && c.y == want.y0 && c.w == want.x1 - want.x0 + 1) found = true; }
            if (!found) painted_both = false;
            (q ? ov_box : sq_box) = want;
        }
        check("F. pop:", have && painted_both && sq_box.y1 == (int)EQ_GROUND_Y - 1 && ov_box.y1 == (int)EQ_GROUND_Y - 1 &&
                             sq_box.x1 - sq_box.x0 > rest_box.x1 - rest_box.x0 && sq_box.y1 - sq_box.y0 < rest_box.y1 - rest_box.y0 &&
                             ov_box.x1 - ov_box.x0 < rest_box.x1 - rest_box.x0 && ov_box.y1 - ov_box.y0 > rest_box.y1 - rest_box.y0,
              "painted at blue's spot through eq_animals_fill: the squash is %d wide by %d high, the overshoot %d by %d, REST %d by %d, the lowest ink row 159 in both (%s)",
              sq_box.x1 - sq_box.x0 + 1, sq_box.y1 - sq_box.y0 + 1, ov_box.x1 - ov_box.x0 + 1, ov_box.y1 - ov_box.y0 + 1, rest_box.x1 - rest_box.x0 + 1, rest_box.y1 - rest_box.y0 + 1,
              painted_both ? "both painted" : "NOT painted");
    }
    // K.: through eq_animals_fill a gesture step of blue from place 0 to 1 paints the elephant where the whale was, and 1 to 2 still the elephant.
    {
        int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
        EqReactAll rr;
        eq_react_clear(rr);
        eq_react_kind(rr, 0, 0, 100, 0);
        EqPageIn page = page_at(steps, 0);
        EqAnimalsIn anim;
        u32 idx[4] = { 0, 0, 0, 0 };
        eq_animals_fill(anim, page, idx, rr, 150);
        u32 before = anim.band[0].animal;
        eq_react_turn(rr, 0, 0, 1, 1, 200);
        idx[0] = 1;
        eq_animals_fill(anim, page, idx, rr, 500);            // the pop is over: the elephant at its rest pose, painted
        paint_scene(page, anim);
        Box want;
        bool found = false;
        if (ink_box((u32)EQ_ELEPHANT, (u32)EQ_POSE_REST, want))
            for (int i = 0; i < sink.count; ++i) { const Call& c = sink.calls[i]; if (!c.is_box && c.x == want.x0 && c.y == want.y0 && c.w == want.x1 - want.x0 + 1) found = true; }
        u32 step1 = anim.band[0].animal;
        eq_react_turn(rr, 0, 1, 2, 1, 600);
        idx[0] = 2;
        eq_animals_fill(anim, page, idx, rr, 900);
        check("K.", before == (u32)EQ_WHALE && step1 == (u32)EQ_ELEPHANT && found && anim.band[0].animal == (u32)EQ_ELEPHANT,
              "a gesture step of blue from place 0 to 1 changes the %s to the %s (its REST ink painted at its place: %s), 1 to 2 still the %s",
              name_of(before), name_of(step1), found ? "yes" : "NO", name_of(anim.band[0].animal));
    }
    // F.: blue at HP 12 with a gain readout (a kind without gain) paints the elephant at its loop pose, not BIG.
    {
        int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
        static const u32 HP12_KINDS[4] = { EQ_HP12, EQ_BELL, EQ_BELL, EQ_HSHELF };
        EqPageIn page = page_kinds(HP12_KINDS, steps, 0);
        page.band[0].readout = EQ_READ_GAIN;
        EqReactAll rr;
        eq_react_clear(rr);
        rr.band[0].phase = 2;
        rr.band[0].strength = 2;
        u32 idx[4] = { 2, 0, 0, 0 };
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, rr, 3000);
        check("F.", anim.band[0].animal == (u32)EQ_ELEPHANT && anim.band[0].pose == eq_pose_of(rr.band[0]) && anim.band[0].pose != (u32)EQ_POSE_BIG,
              "blue at HP 12 with a gain readout paints the %s at its loop pose %u, not BIG (%u)", name_of(anim.band[0].animal), anim.band[0].pose, (u32)EQ_POSE_BIG);
    }
}

// F. NAME BIG: (D-15): every drawn animal whose kind has a gain has a BIG pose, REST drawn at 1.25 times; the others have none. Which
// animals have a gain is worked out from the roster and eq_has_gain, apart from the generator's own list.
static bool has_gain_animal(u32 animal) {
    for (u32 b = 0; b < 4u; ++b)
        for (u32 k = 0; k < OFFERED[b]; ++k) if (eq_animal_of(b, k) == animal && eq_has_gain(OFFERS[b][k])) return true;
    return false;
}

static void checks_big() {
    for (u32 animal = 0; animal < (u32)EQ_ANIMALS; ++animal) {
        if (!drawn(animal)) continue;
        char label[24];
        std::snprintf(label, sizeof label, "F. %s BIG:", EQ_ANIMAL_NAMES[animal]);
        const EqPose& big = pose_of(animal, (u32)EQ_POSE_BIG);
        if (!has_gain_animal(animal)) {
            check(label, big.ink == (unsigned short)EQ_SPRITE_NONE && big.accent == (unsigned short)EQ_SPRITE_NONE && big.shadow == (unsigned short)EQ_SPRITE_NONE,
                  "its kind has no gain: no BIG pose");
            continue;
        }
        Box rest, b;
        bool have = ink_box(animal, (u32)EQ_POSE_REST, rest) && ink_box(animal, (u32)EQ_POSE_BIG, b);
        int w = rest.x1 - rest.x0 + 1, bw = b.x1 - b.x0 + 1;
        bool wide = have && 10 * bw >= 12 * w - 10 && 10 * bw <= 13 * w + 10;
        bool ground = !flier(animal);
        check(label, wide && (!ground || b.y1 == (int)EQ_GROUND_Y - 1),
              "its ink box is %d px wide at BIG, %d at REST (1.2 to 1.3 times, plus or minus 1 px)%s", bw, w,
              ground ? (b.y1 == (int)EQ_GROUND_Y - 1 ? ", its lowest ink row 159" : ", but its lowest ink row is not 159") : ", a flier at its anchor");
    }
}

// S. elephant:, S. rhino:, S. zebra:, S. lion:, S. bear: the parts of the five drawings that are their own (D-03, D-09): the feet stay on row 159
// in every pose of the loop, and louder is a bigger move at the same tempo.
static int accent_sum(u32 animal, u32 q) {
    const EqPose& p = pose_of(animal, q);
    if (p.accent == (unsigned short)EQ_SPRITE_NONE) return 0;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[p.accent];
    int sum = 0;
    for (int r = 0; r < (int)sp.h; ++r) for (int c = 0; c < (int)sp.w; ++c) sum += cover_px(p.accent, c, r);
    return sum;
}

// The ink's cover in the page's columns x_lo to x_hi and rows y_lo to y_hi (a region of a pose).
static int ink_in(u32 animal, u32 q, int x_lo, int x_hi, int y_lo, int y_hi) {
    const EqPose& p = pose_of(animal, q);
    if (p.ink == (unsigned short)EQ_SPRITE_NONE) return 0;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[p.ink];
    int ax = EQ_SPOT_X[EQ_ANIMAL_BAND[animal]], ay = EQ_ANIMAL_FOOT_Y[animal] + (int)p.dy, sum = 0;
    for (int r = 0; r < (int)sp.h; ++r)
        for (int c = 0; c < (int)sp.w; ++c) {
            int x = ax + (int)sp.dx + c, y = ay + (int)sp.dy + r;
            if (x >= x_lo && x <= x_hi && y >= y_lo && y <= y_hi) sum += cover_px(p.ink, c, r);
        }
    return sum;
}

static int ink_top(u32 animal, u32 q) { Box b; return ink_box(animal, q, b) ? b.y0 : 9999; }

static void checks_five() {
    static const u32 FIVE[5] = { EQ_ELEPHANT, EQ_RHINO, EQ_ZEBRA, EQ_LION, EQ_BEAR };
    for (int i = 0; i < 5; ++i) {
        int off_foot = 0;
        for (u32 q = 0; q <= 9u; ++q) { Box b; if (!ink_box(FIVE[i], q, b) || b.y1 != (int)EQ_GROUND_Y - 1) ++off_foot; }
        check("S. five:", off_foot == 0, "the %s's ink stands on row 159 in REST and all nine poses of the loop (%d are not)", name_of(FIVE[i]), off_foot);
    }
    int top[3], arcs[3], arcs_settle[3];
    for (u32 st = 0; st < 3u; ++st) { top[st] = ink_top((u32)EQ_ELEPHANT, 4u + st); arcs[st] = accent_sum((u32)EQ_ELEPHANT, 4u + st); arcs_settle[st] = accent_sum((u32)EQ_ELEPHANT, 7u + st); }
    check("S. elephant:", top[2] < top[1] && top[1] < top[0] && ink_top((u32)EQ_ELEPHANT, 6) < ink_top((u32)EQ_ELEPHANT, 3) && arcs[0] < arcs[1] && arcs[1] < arcs[2] && arcs_settle[0] < arcs_settle[1] && arcs_settle[1] < arcs_settle[2],
          "the trunk goes higher with the strength: the ink's top row at PEAK is %d, %d, %d (strength 3 above BUILD's %d), the arcs' cover %d, %d, %d at PEAK and %d, %d, %d at SETTLE (1, 2, 3)",
          top[0], top[1], top[2], ink_top((u32)EQ_ELEPHANT, 3), arcs[0], arcs[1], arcs[2], arcs_settle[0], arcs_settle[1], arcs_settle[2]);
    int puff[3], puff_settle[3], base = accent_sum((u32)EQ_RHINO, 0);
    for (u32 st = 0; st < 3u; ++st) { puff[st] = accent_sum((u32)EQ_RHINO, 4u + st); puff_settle[st] = accent_sum((u32)EQ_RHINO, 7u + st); }
    check("S. rhino:", puff[0] > base && puff[0] < puff[1] && puff[1] < puff[2] && puff_settle[0] < puff_settle[1] && puff_settle[1] < puff_settle[2],
          "the stamp raises more dust with the strength: the accent's cover is %d at REST, %d, %d, %d at PEAK (1, 2, 3 puffs) and %d, %d, %d at SETTLE", base, puff[0], puff[1], puff[2], puff_settle[0], puff_settle[1], puff_settle[2]);
    int raised[3];
    for (u32 st = 0; st < 3u; ++st) raised[st] = ink_in((u32)EQ_RHINO, 1u + st, 172 - 14, 172 - 6, 150, 159);     // the front leg's place at BUILD
    check("S. rhino:", raised[0] > raised[1] && raised[1] > raised[2], "the front leg is lifted higher with the strength: the ink's cover under its body is %d, %d, %d at BUILD (1, 2, 3)", raised[0], raised[1], raised[2]);
    int kicks[3], legs[4], hind = 0;
    legs[0] = ink_in((u32)EQ_ZEBRA, 0, 228 + 5, 228 + 12, 154, 159);
    for (u32 st = 0; st < 3u; ++st) { kicks[st] = accent_sum((u32)EQ_ZEBRA, 4u + st); legs[1 + st] = ink_in((u32)EQ_ZEBRA, 4u + st, 228 + 5, 228 + 12, 154, 159); }
    hind = legs[0] > legs[1] && legs[1] > legs[2] && legs[2] > legs[3];
    check("S. zebra:", hind && kicks[0] < kicks[1] && kicks[1] < kicks[2],
          "the hind legs leave the ground more with the strength: their ink on the bottom rows is %d at REST and %d, %d, %d at PEAK (about 20, 35, 50 degrees), the motion lines' cover %d, %d, %d (1, 2, 3)",
          legs[0], legs[1], legs[2], legs[3], kicks[0], kicks[1], kicks[2]);
    int roar[3], roar_settle[3], mane[3];
    for (u32 st = 0; st < 3u; ++st) { roar[st] = accent_sum((u32)EQ_LION, 4u + st); roar_settle[st] = accent_sum((u32)EQ_LION, 7u + st); mane[st] = accent_sum((u32)EQ_LION, 1u + st); }
    check("S. lion:", roar[0] < roar[1] && roar[1] < roar[2] && roar_settle[0] < roar_settle[1] && roar_settle[1] < roar_settle[2] && mane[0] < mane[1] && mane[1] < mane[2],
          "the roar is bigger with the strength: the accent's cover (mane, mouth, arcs) is %d, %d, %d at PEAK and %d, %d, %d at SETTLE, %d, %d, %d at BUILD (1, 2, 3)",
          roar[0], roar[1], roar[2], roar_settle[0], roar_settle[1], roar_settle[2], mane[0], mane[1], mane[2]);
    int rear[4];
    rear[0] = mean_row((u32)EQ_BEAR, 0, 124, 367);
    for (u32 st = 0; st < 3u; ++st) rear[1 + st] = mean_row((u32)EQ_BEAR, 4u + st, 124, 367);
    check("S. bear:", rear[1] > 0 && rear[0] > rear[1] && rear[1] > rear[2] && rear[2] > rear[3],
          "the bear rears higher with the strength: the mean row of its ink is %d.%02d at REST and %d.%02d, %d.%02d, %d.%02d at PEAK (about 15, 30, 45 degrees)",
          rear[0] / 100, rear[0] % 100, rear[1] / 100, rear[1] % 100, rear[2] / 100, rear[2] % 100, rear[3] / 100, rear[3] % 100);
    // K.: ochre's four kinds paint the tiger, zebra, lion and bear in turn through eq_animals_fill, and a gain readout on ochre's band-pass
    // (a kind without gain) paints the lion at its loop pose, not BIG.
    static const u32 OCHRE[4] = { EQ_TIGER, EQ_ZEBRA, EQ_LION, EQ_BEAR };
    static const u32 OCHRE_KIND[4] = { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_LSHELF };
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    int all = 0;
    char names[64] = "";
    for (u32 k = 0; k < 4u; ++k) {
        u32 kinds[4] = { EQ_LSHELF, OCHRE_KIND[k], EQ_BELL, EQ_HSHELF }, idx[4] = { 0, k, 0, 0 };
        EqPageIn page = page_kinds(kinds, steps, 0);
        EqReactAll react;
        eq_react_clear(react);
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, react, 0);
        paint_scene(page, anim);
        if (anim.band[1].animal == OCHRE[k] && ink_painted(OCHRE[k], (u32)EQ_POSE_REST)) ++all;
        std::snprintf(names + std::strlen(names), sizeof names - std::strlen(names), "%s%s", k ? ", " : "", name_of(anim.band[1].animal));
    }
    check("K.", all == 4, "ochre's bell, notch, band-pass and low shelf paint the %s (each REST ink mask at its place on the page: %d of 4)", names, all);
    {
        u32 kinds[4] = { EQ_LSHELF, EQ_BPASS, EQ_BELL, EQ_HSHELF }, idx[4] = { 0, 2, 0, 0 };
        EqPageIn page = page_kinds(kinds, steps, 0);
        page.band[1].readout = EQ_READ_GAIN;
        EqReactAll react;
        eq_react_clear(react);
        react.band[1].phase = 2;
        react.band[1].strength = 2;
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, react, 3000);
        paint_scene(page, anim);
        check("K.", anim.band[1].animal == (u32)EQ_LION && anim.band[1].pose == eq_pose_of(react.band[1]) && anim.band[1].pose != (u32)EQ_POSE_BIG && ink_painted((u32)EQ_LION, anim.band[1].pose),
              "a gain readout on ochre's band-pass paints the %s at its loop pose %u (its ink painted), not BIG", name_of(anim.band[1].animal), anim.band[1].pose);
    }
}

// S. hedgehog: (D-03, D-09, D-16): it stands on row 159 in every pose, its spikes grow with the strength and go down again at SETTLE, its
// body is puffed at BUILD; K.: a gesture step of grey from place 0 to 1 paints the hedgehog where the rabbit was, with the pop at grey's spot.
static int box_h(u32 animal, u32 q) { Box b; return ink_box(animal, q, b) ? b.y1 - b.y0 + 1 : -1; }
static int box_w(u32 animal, u32 q) { Box b; return ink_box(animal, q, b) ? b.x1 - b.x0 + 1 : -1; }

static void checks_hedgehog() {
    int off_foot = 0;
    for (u32 q = 0; q <= 9u; ++q) { Box b; if (!ink_box((u32)EQ_HEDGEHOG, q, b) || b.y1 != (int)EQ_GROUND_Y - 1) ++off_foot; }
    check("S. hedgehog:", off_foot == 0, "the ink's lowest row is 159 in REST and all nine poses of the loop (%d are not)", off_foot);
    int top[3], tips[3], settle_top[3];
    for (u32 st = 0; st < 3u; ++st) { top[st] = ink_top((u32)EQ_HEDGEHOG, 4u + st); tips[st] = accent_sum((u32)EQ_HEDGEHOG, 4u + st); settle_top[st] = ink_top((u32)EQ_HEDGEHOG, 7u + st); }
    int rest_top = ink_top((u32)EQ_HEDGEHOG, 0), rest_tips = accent_sum((u32)EQ_HEDGEHOG, 0);
    check("S. hedgehog:", top[2] < top[1] && top[1] < top[0] && top[0] < rest_top && rest_tips < tips[0] && tips[0] < tips[1] && tips[1] < tips[2],
          "the spikes are longer with the strength: the ink's top row is %d at REST and %d, %d, %d at PEAK, the tips' cover %d at REST and %d, %d, %d (strength 1, 2, 3)",
          rest_top, top[0], top[1], top[2], rest_tips, tips[0], tips[1], tips[2]);
    check("S. hedgehog:", settle_top[0] > top[0] && settle_top[1] > top[1] && settle_top[2] > top[2],
          "SETTLE's spikes are lower than PEAK's at each strength: the top row %d, %d, %d against %d, %d, %d", settle_top[0], settle_top[1], settle_top[2], top[0], top[1], top[2]);
    check("S. hedgehog:", box_h((u32)EQ_HEDGEHOG, 1) > box_h((u32)EQ_HEDGEHOG, 0) && ink_in((u32)EQ_HEDGEHOG, 1, 282 - 14, 282 + 18, 120, 159) > ink_in((u32)EQ_HEDGEHOG, 0, 282 - 14, 282 + 18, 120, 159),
          "BUILD puffs the body: the ink box is %d rows high against REST's %d, the body's ink cover %d against %d", box_h((u32)EQ_HEDGEHOG, 1), box_h((u32)EQ_HEDGEHOG, 0),
          ink_in((u32)EQ_HEDGEHOG, 1, 282 - 14, 282 + 18, 120, 159), ink_in((u32)EQ_HEDGEHOG, 0, 282 - 14, 282 + 18, 120, 159));
    // K.: grey's notch at place 1 paints the hedgehog where the rabbit was; one press+turn step from place 0 gives the squash, then the overshoot.
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    static const u32 NOTCH_GREY[4] = { EQ_LSHELF, EQ_BELL, EQ_NOTCH, EQ_HSHELF };
    EqPageIn page = page_kinds(NOTCH_GREY, steps, 0);
    u32 before[4] = { 0, 0, 0, 0 }, after[4] = { 0, 0, 1, 0 };
    EqReactAll react;
    eq_react_clear(react);
    EqAnimalsIn anim;
    eq_animals_fill(anim, page, before, react, 4000);
    u32 rabbit_pose = anim.band[2].pose, rabbit_animal = anim.band[2].animal;
    paint_scene(page, anim);
    bool rabbit_there = rabbit_animal == (u32)EQ_RABBIT && ink_painted((u32)EQ_RABBIT, rabbit_pose);
    eq_react_kind(react, 2, 0, 4000, 0);
    eq_react_turn(react, 2, 0, 1, 1, 5000);
    eq_animals_fill(anim, page, after, react, 5000);
    paint_scene(page, anim);
    u32 squash_pose = anim.band[2].pose, squash_animal = anim.band[2].animal;
    bool squash_there = ink_painted((u32)EQ_HEDGEHOG, squash_pose);
    eq_animals_fill(anim, page, after, react, 5070);
    paint_scene(page, anim);
    u32 over_pose = anim.band[2].pose;
    bool over_there = ink_painted((u32)EQ_HEDGEHOG, over_pose);
    check("K.", rabbit_there && squash_animal == (u32)EQ_HEDGEHOG && squash_pose == (u32)EQ_POSE_POP && squash_there && over_pose == (u32)EQ_POSE_POP + 1u && over_there,
          "a press+turn step of grey from place 0 to 1 (was 0, index 1, turns 1): the %s at REST before it (ink painted: %s), then the %s's squash (pose %u) at 0 ms and overshoot (pose %u) at 70 ms, each ink mask at grey's spot",
          name_of(rabbit_animal), rabbit_there ? "yes" : "NO", name_of(squash_animal), squash_pose, over_pose);
    // grey's place 1 with no gesture paints the hedgehog at REST at once (a load or a hold: no pop)
    EqReactAll quiet;
    eq_react_clear(quiet);
    eq_animals_fill(anim, page, after, quiet, 6000);
    paint_scene(page, anim);
    check("K.", anim.band[2].animal == (u32)EQ_HEDGEHOG && anim.band[2].pose == (u32)EQ_POSE_REST && ink_painted((u32)EQ_HEDGEHOG, (u32)EQ_POSE_REST) && !ink_painted((u32)EQ_RABBIT, (u32)EQ_POSE_REST),
          "grey's place 1 paints the %s in REST where the rabbit stood (the rabbit's ink is not painted: %s)", name_of(anim.band[2].animal), ink_painted((u32)EQ_RABBIT, (u32)EQ_POSE_REST) ? "it is" : "right");
}

// The highest row of one pose's ink within the page columns x_lo to x_hi (a cover of 96 or more): the back of the cat, apart from its tail.
static int top_in(u32 animal, u32 q, int x_lo, int x_hi) {
    const EqPose& p = pose_of(animal, q);
    if (p.ink == (unsigned short)EQ_SPRITE_NONE) return 9999;
    const EqSprite& sp = EQ_ANIMAL_SPRITES[p.ink];
    int ax = EQ_SPOT_X[EQ_ANIMAL_BAND[animal]], ay = EQ_ANIMAL_FOOT_Y[animal] + (int)p.dy;
    for (int r = 0; r < (int)sp.h; ++r)
        for (int c = 0; c < (int)sp.w; ++c) {
            int x = ax + (int)sp.dx + c;
            if (x >= x_lo && x <= x_hi && cover_px(p.ink, c, r) >= 96) return ay + (int)sp.dy + r;
        }
    return 9999;
}

static int right_edge(u32 animal, u32 q) { Box b; return ink_box(animal, q, b) ? b.x1 : -9999; }

// S. cat: and S. squirrel: (D-03, D-09, RESEARCH Pitfall 6): both face left (the template faces right and is mirrored), stand on row 159 in every
// pose of the loop, and the move is bigger with the strength; K.: grey's four kinds paint the rabbit, hedgehog, cat and squirrel in turn.
static void checks_cat_squirrel() {
    const int ax = EQ_SPOT_X[2];
    int off_foot = 0;
    for (u32 q = 0; q <= 9u; ++q) { Box b; if (!ink_box((u32)EQ_CAT, q, b) || b.y1 != (int)EQ_GROUND_Y - 1) ++off_foot; }
    check("S. cat:", off_foot == 0, "the ink's lowest row is 159 in REST and all nine poses of the loop (%d are not)", off_foot);
    int rest_back = top_in((u32)EQ_CAT, 0, ax - 6, ax + 6), arch[3], build[3], settle[3];
    bool ok = rest_back < 9999;
    for (u32 st = 0; st < 3u; ++st) {
        arch[st] = rest_back - top_in((u32)EQ_CAT, 4u + st, ax - 6, ax + 6);          // rows above REST's back
        build[st] = rest_back - top_in((u32)EQ_CAT, 1u + st, ax - 6, ax + 6);
        settle[st] = rest_back - top_in((u32)EQ_CAT, 7u + st, ax - 6, ax + 6);
    }
    ok = ok && arch[0] >= 2 && arch[0] <= 4 && arch[1] >= 4 && arch[1] <= 6 && arch[2] >= 6 && arch[2] <= 8;
    check("S. cat:", ok, "the back is arched higher with the strength: it rises %d, %d, %d rows above REST's at PEAK (about 3, 5, 7), %d, %d, %d at BUILD and %d, %d, %d at SETTLE",
          arch[0], arch[1], arch[2], build[0], build[1], build[2], settle[0], settle[1], settle[2]);
    check("S. cat:", build[0] < arch[0] && build[1] < arch[1] && build[2] < arch[2] && settle[0] < arch[0] && settle[1] < arch[1] && settle[2] < arch[2] &&
                     build[0] <= build[1] && build[1] <= build[2] && settle[0] <= settle[1] && settle[1] <= settle[2],
          "BUILD and SETTLE are lower than PEAK at each strength and do not fall with it (%d, %d, %d and %d, %d, %d rows above REST's)", build[0], build[1], build[2], settle[0], settle[1], settle[2]);
    int ticks[3], ticks_settle[3];
    for (u32 st = 0; st < 3u; ++st) { ticks[st] = accent_sum((u32)EQ_CAT, 4u + st); ticks_settle[st] = accent_sum((u32)EQ_CAT, 7u + st); }
    check("S. cat:", ticks[0] < ticks[1] && ticks[1] < ticks[2] && ticks_settle[0] < ticks_settle[1] && ticks_settle[1] < ticks_settle[2] && accent_sum((u32)EQ_CAT, 0) < ticks[0],
          "the fur ticks are more with the strength: the accent's cover is %d at REST (whiskers), %d, %d, %d at PEAK and %d, %d, %d at SETTLE (1, 2, 3)",
          accent_sum((u32)EQ_CAT, 0), ticks[0], ticks[1], ticks[2], ticks_settle[0], ticks_settle[1], ticks_settle[2]);
    Box whisk, tail;
    bool have = sprite_box(pose_of((u32)EQ_CAT, 0).accent, ax, EQ_ANIMAL_FOOT_Y[EQ_CAT], whisk) && ink_box((u32)EQ_CAT, 0, tail);
    check("S. cat:", have && whisk.x1 < ax && tail.x1 > ax + 12,
          "it faces left: its whiskers' box ends at x %d (left of its spot x %d) and its tail reaches x %d on the right", have ? whisk.x1 : 0, ax, have ? tail.x1 : 0);
    // the squirrel
    off_foot = 0;
    for (u32 q = 0; q <= 9u; ++q) { Box b; if (!ink_box((u32)EQ_SQUIRREL, q, b) || b.y1 != (int)EQ_GROUND_Y - 1) ++off_foot; }
    check("S. squirrel:", off_foot == 0, "the ink's lowest row is 159 in REST and all nine poses of the loop (%d are not)", off_foot);
    int reach[3], reach_build[3], reach_settle[3], lines[3];
    int reach_rest = right_edge((u32)EQ_SQUIRREL, 0);
    for (u32 st = 0; st < 3u; ++st) {
        reach[st] = right_edge((u32)EQ_SQUIRREL, 4u + st); reach_build[st] = right_edge((u32)EQ_SQUIRREL, 1u + st); reach_settle[st] = right_edge((u32)EQ_SQUIRREL, 7u + st);
        lines[st] = accent_sum((u32)EQ_SQUIRREL, 4u + st);
    }
    check("S. squirrel:", reach_build[0] >= reach_rest && reach_build[2] > reach_rest && reach[0] < reach_rest && reach[1] < reach[0] && reach[2] < reach[1] &&
                          reach_settle[0] > reach[0] && reach_settle[1] > reach[1] && reach_settle[2] > reach[2] && reach_settle[2] < reach_rest,
          "the tail is flicked further over the back with the strength: the ink's right edge is x %d at REST, %d, %d, %d at PEAK (20, 40, 60 degrees), %d, %d, %d at BUILD (drawn back) and %d, %d, %d at SETTLE",
          reach_rest, reach[0], reach[1], reach[2], reach_build[0], reach_build[1], reach_build[2], reach_settle[0], reach_settle[1], reach_settle[2]);
    check("S. squirrel:", lines[0] < lines[1] && lines[1] < lines[2] && lines[0] > accent_sum((u32)EQ_SQUIRREL, 0),
          "the motion lines are more with the strength: the accent's cover is %d at REST (the tail's inner line), %d, %d, %d at PEAK (1, 2, 3 lines)", accent_sum((u32)EQ_SQUIRREL, 0), lines[0], lines[1], lines[2]);
    Box inner;
    have = sprite_box(pose_of((u32)EQ_SQUIRREL, 0).accent, ax, EQ_ANIMAL_FOOT_Y[EQ_SQUIRREL], inner) && ink_box((u32)EQ_SQUIRREL, 0, tail);
    check("S. squirrel:", have && inner.x0 > ax && tail.x0 < ax - 8,
          "it faces left: its tail's inner line starts at x %d (right of its spot x %d) and its head reaches x %d on the left", have ? inner.x0 : 0, ax, have ? tail.x0 : 0);
    // K.: grey's four kinds, as ochre's: each REST ink mask at its place on the painted page
    static const u32 GREY[4] = { EQ_RABBIT, EQ_HEDGEHOG, EQ_CAT, EQ_SQUIRREL };
    static const u32 GREY_KIND[4] = { EQ_BELL, EQ_NOTCH, EQ_BPASS, EQ_HSHELF };
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    int all = 0;
    char names[64] = "";
    for (u32 k = 0; k < 4u; ++k) {
        u32 kinds[4] = { EQ_LSHELF, EQ_BELL, GREY_KIND[k], EQ_HSHELF }, idx[4] = { 0, 0, k, 0 };
        EqPageIn page = page_kinds(kinds, steps, 0);
        EqReactAll react;
        eq_react_clear(react);
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, react, 0);
        paint_scene(page, anim);
        if (anim.band[2].animal == GREY[k] && ink_painted(GREY[k], (u32)EQ_POSE_REST)) ++all;
        std::snprintf(names + std::strlen(names), sizeof names - std::strlen(names), "%s%s", k ? ", " : "", name_of(anim.band[2].animal));
    }
    check("K.", all == 4, "grey's bell, notch, band-pass and high shelf paint the %s (each REST ink mask at its place on the page: %d of 4)", names, all);
    // a gain readout on grey's high shelf stands the squirrel in its BIG pose; on the band-pass (no gain) the cat stays in its loop pose
    for (int with_gain = 0; with_gain < 2; ++with_gain) {
        u32 kinds[4] = { EQ_LSHELF, EQ_BELL, with_gain ? (u32)EQ_HSHELF : (u32)EQ_BPASS, EQ_HSHELF }, idx[4] = { 0, 0, with_gain ? 3u : 2u, 0 };
        EqPageIn page = page_kinds(kinds, steps, 0);
        page.band[2].readout = EQ_READ_GAIN;
        EqReactAll react;
        eq_react_clear(react);
        react.band[2].phase = 2;
        react.band[2].strength = 2;
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, react, 3000);
        paint_scene(page, anim);
        u32 want_animal = with_gain ? (u32)EQ_SQUIRREL : (u32)EQ_CAT, want_pose = with_gain ? (u32)EQ_POSE_BIG : eq_pose_of(react.band[2]);
        check("K.", anim.band[2].animal == want_animal && anim.band[2].pose == want_pose && ink_painted(want_animal, want_pose),
              "a gain readout on grey's %s paints the %s at pose %u (%s), its ink painted", with_gain ? "high shelf" : "band-pass", name_of(anim.band[2].animal), anim.band[2].pose,
              with_gain ? "BIG" : "its loop pose, not BIG");
    }
}

// S. bat: and S. butterfly: (D-02, D-03, D-04, D-09): the fliers hang at their anchor row 108, the bat beats deeper and bobs higher with the strength, the
// butterfly folds its wings further and rises higher; K.: red's six kinds paint the bird, the bat (all four slopes) and the butterfly.
static void checks_bat_butterfly() {
    int dy_bat[3], dy_fly[3], h_bat[3], w_fly[3], w_build[3], w_settle[3], top_build[3];
    for (u32 st = 0; st < 3u; ++st) {
        dy_bat[st] = (int)pose_of((u32)EQ_BAT, 4u + st).dy;
        dy_fly[st] = (int)pose_of((u32)EQ_BUTTERFLY, 4u + st).dy;
        h_bat[st] = box_h((u32)EQ_BAT, 4u + st);
        w_fly[st] = box_w((u32)EQ_BUTTERFLY, 4u + st);
        w_build[st] = box_w((u32)EQ_BUTTERFLY, 1u + st);
        w_settle[st] = box_w((u32)EQ_BUTTERFLY, 7u + st);
        top_build[st] = top_in((u32)EQ_BAT, 1u + st, EQ_SPOT_X[3] - 28, EQ_SPOT_X[3] - 10);
    }
    int still_dy = 0;
    for (u32 q = 0; q <= 9u; ++q) if (q < 4u || q > 6u) still_dy += (int)pose_of((u32)EQ_BAT, q).dy + (int)pose_of((u32)EQ_BUTTERFLY, q).dy;
    check("S. bat:", EQ_ANIMAL_FOOT_Y[EQ_BAT] == 108 && EQ_ANIMAL_FOOT_Y[EQ_BUTTERFLY] == 108 && EQ_ANIMAL_BAND[EQ_BAT] == 3u && EQ_ANIMAL_BAND[EQ_BUTTERFLY] == 3u && still_dy == 0,
          "the bat and the butterfly are red's, anchored at row %d and x %d (the bird's height and spot), and only PEAK has a pose dy", EQ_ANIMAL_FOOT_Y[EQ_BAT], EQ_SPOT_X[3]);
    check("S. bat:", dy_bat[0] == -2 && dy_bat[1] == -4 && dy_bat[2] == -6 && h_bat[0] < h_bat[1] && h_bat[1] < h_bat[2],
          "PEAK's beat is deeper and the body higher with the strength: pose dy %d, %d, %d (-2, -4, -6), the wings reach lower against the body: the ink box is %d, %d, %d rows high", dy_bat[0], dy_bat[1], dy_bat[2], h_bat[0], h_bat[1], h_bat[2]);
    int rest_wing = top_in((u32)EQ_BAT, 0, EQ_SPOT_X[3] - 28, EQ_SPOT_X[3] - 10);
    check("S. bat:", top_build[0] < rest_wing && top_build[1] <= top_build[0] && top_build[2] <= top_build[1] &&
                     pose_of((u32)EQ_BAT, 7).ink == pose_of((u32)EQ_BAT, 0).ink && accent_sum((u32)EQ_BAT, 0) > 0,
          "BUILD's wings are raised above REST's (the left wing's top row %d, %d, %d against %d) and SETTLE's are level, REST's drawing; the ribs are in the accent (cover %d)",
          top_build[0], top_build[1], top_build[2], rest_wing, accent_sum((u32)EQ_BAT, 0));
    check("S. butterfly:", dy_fly[0] == -3 && dy_fly[1] == -6 && dy_fly[2] == -9 && w_fly[0] > w_fly[1] && w_fly[1] > w_fly[2] && w_fly[0] < box_w((u32)EQ_BUTTERFLY, 0),
          "PEAK folds the wings further and rises higher with the strength: pose dy %d, %d, %d (-3, -6, -9), the ink box is %d, %d, %d px wide against %d at REST", dy_fly[0], dy_fly[1], dy_fly[2], w_fly[0], w_fly[1], w_fly[2], box_w((u32)EQ_BUTTERFLY, 0));
    check("S. butterfly:", w_build[0] < box_w((u32)EQ_BUTTERFLY, 0) && w_build[0] > w_fly[0] && w_build[2] > w_fly[2] && w_settle[0] > w_fly[0] && w_settle[2] > w_fly[2] && w_settle[2] < box_w((u32)EQ_BUTTERFLY, 0) &&
                          accent_sum((u32)EQ_BUTTERFLY, 0) > 0,
          "BUILD closes the wings (%d, %d, %d px wide) and SETTLE opens them again (%d, %d, %d), both between REST's %d and PEAK's; the spots are in the accent (cover %d)",
          w_build[0], w_build[1], w_build[2], w_settle[0], w_settle[1], w_settle[2], box_w((u32)EQ_BUTTERFLY, 0), accent_sum((u32)EQ_BUTTERFLY, 0));
    // K.: red's six kinds in OFFERS' order paint the bird, the bat (LP 6, 12, 24, 36, one animal) and the butterfly, each REST ink mask at its place on the page
    static const u32 RED[6] = { EQ_BIRD, EQ_BAT, EQ_BAT, EQ_BAT, EQ_BAT, EQ_BUTTERFLY };
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    int all = 0;
    char names[96] = "";
    for (u32 k = 0; k < 6u; ++k) {
        u32 kinds[4] = { EQ_LSHELF, EQ_BELL, EQ_BELL, OFFERS[3][k] }, idx[4] = { 0, 0, 0, k };
        EqPageIn page = page_kinds(kinds, steps, 0);
        EqReactAll react;
        eq_react_clear(react);
        EqAnimalsIn anim;
        eq_animals_fill(anim, page, idx, react, 0);
        paint_scene(page, anim);
        if (anim.band[3].animal == RED[k] && ink_painted(RED[k], (u32)EQ_POSE_REST)) ++all;
        std::snprintf(names + std::strlen(names), sizeof names - std::strlen(names), "%s%s", k ? ", " : "", name_of(anim.band[3].animal));
    }
    check("K.", all == 6, "red's high shelf, LP 6, LP 12, LP 24, LP 36 and notch paint the %s (each REST ink mask at its place on the page: %d of 6)", names, all);
}

// S. roster: and K. the whole roster (D-01, ANIM-02): all 14 animals are drawn, every kind of every band paints one with ink in REST, and the generator's completeness
// holds in the header: REST, the nine loop poses and the two pops have ink for every animal, BIG for exactly the animals whose kind has a gain (found from
// OFFERS and eq_has_gain, apart from the generator's list), and each of the ten animals that are not a band's main one is 0.6 to 1.5 times its main animal's rest box.
static void checks_roster_complete() {
    int drawn_count = 0, poses_ok = 0, big_count = 0, big_wrong = 0, class_ok = 0, others = 0;
    char big_names[96] = "";
    for (u32 animal = 0; animal < (u32)EQ_ANIMALS; ++animal) {
        if (drawn(animal)) ++drawn_count;
        bool all_poses = true;
        for (u32 q = 0; q < (u32)EQ_POSES; ++q) {
            bool ink = pose_of(animal, q).ink != (unsigned short)EQ_SPRITE_NONE;
            if (q != (u32)EQ_POSE_BIG && !ink) all_poses = false;
            if (q == (u32)EQ_POSE_BIG) {
                if (ink != has_gain_animal(animal)) ++big_wrong;
                if (ink) { std::snprintf(big_names + std::strlen(big_names), sizeof big_names - std::strlen(big_names), "%s%s", big_count ? ", " : "", name_of(animal)); ++big_count; }
            }
        }
        if (all_poses) ++poses_ok;
        u32 main_animal = (u32)EQ_ROSTER[EQ_ANIMAL_BAND[animal]][0];
        if (animal != main_animal) {
            ++others;
            Box r, m;
            if (ink_box(animal, (u32)EQ_POSE_REST, r) && ink_box(main_animal, (u32)EQ_POSE_REST, m)) {
                int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1, mw = m.x1 - m.x0 + 1, mh = m.y1 - m.y0 + 1;
                if (10 * w >= 6 * mw && 10 * w <= 15 * mw && 10 * h >= 6 * mh && 10 * h <= 15 * mh) ++class_ok;
            }
        }
    }
    check("S. roster:", drawn_count == (int)EQ_ANIMALS && poses_ok == (int)EQ_ANIMALS,
          "%d of %d animals are drawn and %d of them have ink in REST, the nine loop poses and both pops", drawn_count, (int)EQ_ANIMALS, poses_ok);
    check("S. roster:", big_wrong == 0 && big_count == 6, "BIG has ink exactly for the %d animals whose kind has a gain: %s (%d wrong)", big_count, big_names, big_wrong);
    check("S. roster:", others == 10 && class_ok == 10, "each of the %d animals that are not their band's main one is 0.6 to 1.5 times its rest box in width and height (%d are)", others, class_ok);
    int painted = 0, no_ink = 0;
    u32 seen = 0;
    for (u32 b = 0; b < 4u; ++b)
        for (u32 k = 0; k < OFFERED[b]; ++k) {
            u32 animal = eq_animal_of(b, k);
            Box rest;
            if (animal >= (u32)EQ_ANIMALS || !ink_box(animal, (u32)EQ_POSE_REST, rest)) ++no_ink;
            else { ++painted; seen |= 1u << animal; }
        }
    int distinct = 0;
    for (u32 a = 0; a < (u32)EQ_ANIMALS; ++a) if (seen & (1u << a)) ++distinct;
    check("K.", no_ink == 0 && distinct == (int)EQ_ANIMALS, "every kind of every band (%d in all) paints an animal with ink in REST, and together they are all %d animals (%d distinct, %d with no ink)", painted, (int)EQ_ANIMALS, distinct, no_ink);
}

// The pixels an animal's masks cover (a cover of 1 or more), set into one picture's flags: a sink that only notes them.
struct CoverSink {
    unsigned char* flags;
    void mask(int x, int y, int w, int h, const unsigned char* cover, int stride, unsigned) {
        for (int c = 0; c < w; ++c)
            for (int r = 0; r < h; ++r) {
                int px = x + c, py = y + r;
                if (cover[c + r * stride] && px >= 0 && py >= 0 && px < PIC_W && py < PIC_H) flags[py * PIC_W + px] = 1;
            }
    }
    void box(int, int, int, int, unsigned) {}
};

static unsigned char band_pixels[4][PIC_W * PIC_H];

// S. scene: the pixels of every pose of every drawn animal of one band, set apart from the other bands'; and none of them on a
// corner's ink in the widest-readout scene of the A. check (all four corners at their widest readout at once).
static void checks_scene() {
    std::memset(band_pixels, 0, sizeof band_pixels);
    int drawn_count = 0;
    for (u32 animal = 0; animal < (u32)EQ_ANIMALS; ++animal) {
        if (!drawn(animal)) continue;
        ++drawn_count;
        CoverSink cs = { band_pixels[EQ_ANIMAL_BAND[animal]] };
        for (u32 q = 0; q < (u32)EQ_POSES; ++q) eq_paint_animal(cs, EQ_ANIMAL_BAND[animal], animal, q, EQ_SPOT_X[EQ_ANIMAL_BAND[animal]], EQ_ANIMAL_FOOT_Y[animal]);
    }
    int shared = 0, pairs = 0, first_x = -1, first_y = -1, first_a = -1, first_b = -1;
    for (u32 a = 0; a < 4u; ++a)
        for (u32 b = a + 1u; b < 4u; ++b) {
            ++pairs;
            for (int i = 0; i < PIC_W * PIC_H; ++i)
                if (band_pixels[a][i] && band_pixels[b][i]) {
                    if (shared++ == 0) { first_x = i % PIC_W; first_y = i / PIC_W; first_a = (int)a; first_b = (int)b; }
                }
        }
    check("S. scene:", shared == 0, "the pixels of every pose of the %d drawn animals: no band's share one with another band's (%d shared, %d pairs of bands; first at x %d y %d, bands %d and %d)",
          drawn_count, shared, pairs, first_x, first_y, first_a, first_b);
    // and grey's animals touch neither ochre's nor red's in any pose: no pixel of one is next to a pixel of the other's (the 8 neighbours), so a pixel at least stays between them
    // (whale and lion, bands 0 and 1, meet at the whale's tail fin since plan 07-04: not this plan's and not looked at here)
    int touching = 0, touch_x = -1, touch_y = -1, touch_a = -1, touch_b = -1;
    for (u32 a = 0; a < 4u; ++a)
        for (u32 b = a + 1u; b < 4u; ++b)
            for (int y = (a == 2u || b == 2u) ? 1 : PIC_H; y < PIC_H - 1; ++y)
                for (int x = 1; x < PIC_W - 1; ++x) {
                    if (!band_pixels[a][y * PIC_W + x]) continue;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (band_pixels[b][(y + dy) * PIC_W + x + dx]) { if (touching++ == 0) { touch_x = x; touch_y = y; touch_a = (int)a; touch_b = (int)b; } }
                }
    check("S. scene:", touching == 0, "grey's animals touch neither ochre's nor red's in any pose: %d touching pixel pairs (first at x %d y %d, bands %d and %d)", touching, touch_x, touch_y, touch_a, touch_b);
    // The widest corners: the widest label's kind and the widest numeral's step of each band, as the A. check finds them.
    int wide_step[4];
    char text[12];
    for (u32 b = 0; b < 4u; ++b) {
        int ww = -1;
        wide_step[b] = (int)STEP_LEAST[b];
        for (int s = (int)STEP_LEAST[b]; s <= (int)STEP_MOST[b]; ++s) {
            const char* t = numeral_of(text, s, b);
            int wd = eq_ink_right(EQ_FACE_BIG, t) - eq_ink_left(EQ_FACE_BIG, t);
            if (wd > ww) { ww = wd; wide_step[b] = s; }
        }
    }
    static const u32 K[4] = { EQ_HP36, EQ_BELL, EQ_HSHELF, EQ_LP36 };
    static unsigned char corner_pixels[PIC_W * PIC_H];
    std::memset(corner_pixels, 0, sizeof corner_pixels);
    for (int variant = 0; variant < 2; ++variant) {
        EqCornerIn in[4];
        for (u32 o = 0; o < 4u; ++o) {
            in[o].kind = K[o]; in[o].q = 3; in[o].gain = 0; in[o].off = 0; in[o].heard = 1; in[o].hz = eq_hz_of((u32)wide_step[o]);
            in[o].readout = (o == 1u || o == 2u) ? (variant ? (u32)EQ_READ_TYPE : (u32)EQ_READ_GAIN) : (u32)EQ_READ_Q;
        }
        scene_faults(in);                                // paints the four corners into `sink`
        for (int i = 0; i < PIC_W * PIC_H; ++i) if (sink.pic[i]) corner_pixels[i] = 1;
    }
    int on_ink = 0, corner_total = 0;
    for (int i = 0; i < PIC_W * PIC_H; ++i) {
        corner_total += corner_pixels[i];
        for (u32 b = 0; b < 4u; ++b) if (corner_pixels[i] && band_pixels[b][i]) ++on_ink;
    }
    check("S. scene:", on_ink == 0 && corner_total > 0, "no pixel of any pose of any animal is on a corner's ink in the widest-readout scene (%d corner pixels, %d shared)", corner_total, on_ink);
}

// ---------------------------------------------------------------- the reaction rules (V., M.) and the page's states (H., F.)

// The word the audio thread hands over for one band alone on a sine of `amp` of full scale at `hz`, run by eq_block and
// eq_meter_hand as eq_process does: the most word of the second part of 0.58 s.
static u32 meter_word(u32 band, u32 kind, int step, u32 gain, double hz, double amp) {
    static Eq e;
    EqSet set[4] = { { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 }, { 0, EQ_OFF, 0, 24 } };
    set[band].step = (u32)step; set[band].kind = kind; set[band].q = 1; set[band].gain = gain;
    volatile u32 lv[4] = { 0, 0, 0, 0 };
    u32 most = 0;
    const double rate = 44100.0;
    for (u32 blk = 0; blk < 400u; ++blk) {
        int l[64], r[64];
        for (u32 i = 0; i < 64u; ++i) {
            double t = (double)(blk * 64u + i) / rate;
            l[i] = r[i] = (int)std::lround(amp * std::sin(2.0 * M_PI * hz * t) * 2147483648.0);
        }
        eq_block(e, l, r, 64, set, blk == 0);
        if (eq_meter_hand(e, lv) && blk >= 100u && lv[band] > most) most = lv[band];
    }
    return most;
}

static double db_of_word(u32 level) { return level ? 20.0 * std::log10((double)level / 67108864.0) : -99.0; }

static void checks_levels() {
    // V. the strength at each threshold: the higher one at the threshold itself (ANIM-04 adjacency).
    check("V.", eq_strength((u32)EQ_T1 - 1u) == 0u && eq_strength((u32)EQ_T1) == 1u && eq_strength((u32)EQ_T2 - 1u) == 1u && eq_strength((u32)EQ_T2) == 2u &&
                eq_strength((u32)EQ_T3 - 1u) == 2u && eq_strength((u32)EQ_T3) == 3u && eq_strength(0) == 0u && eq_strength(0xFFFFFFFFu) == 3u,
          "the strength at EQ_T1 - 1, EQ_T1, EQ_T2 - 1, EQ_T2, EQ_T3 - 1, EQ_T3 is %u %u %u %u %u %u (want 0 1 1 2 2 3)", eq_strength((u32)EQ_T1 - 1u), eq_strength((u32)EQ_T1),
          eq_strength((u32)EQ_T2 - 1u), eq_strength((u32)EQ_T2), eq_strength((u32)EQ_T3 - 1u), eq_strength((u32)EQ_T3));
    // V. the cut compensation table: entry h is 256 x 10^(h/40), the ratio 10^(|g|/20) of a cut of h half dB, to within 1.
    int worst = 0;
    for (int h = 0; h < 25; ++h) {
        int want = (int)std::lround(256.0 * std::pow(10.0, h / 40.0));
        int d = (int)EQ_COMP_Q8[h] - want;
        if (d < 0) d = -d;
        if (d > worst) worst = d;
    }
    check("V.", worst <= 1 && EQ_COMP_Q8[0] == 256 && EQ_COMP_Q8[24] >= 1018 && EQ_COMP_Q8[24] <= 1020, "EQ_COMP_Q8[h] is within %d of 256 x 10^(h/40) for h 0 to 24 (limit 1), from %u to %u", worst, (unsigned)EQ_COMP_Q8[0], (unsigned)EQ_COMP_Q8[24]);
    // V. a cut counts like a boost (D-06): ochre's bell at -12 and at +12 dB on one 494 Hz sine, at three amplitudes chosen for
    // strengths 1, 2 and 3: the levels within 1 dB of each other, and the same strength.
    static const double AMP[3] = { 0.004, 0.025, 0.25 };
    bool ok = true;
    char said[320] = "";
    for (int i = 0; i < 3; ++i) {
        u32 wc = meter_word(1, EQ_BELL, 111, 0, 494.0, AMP[i]), wb = meter_word(1, EQ_BELL, 111, 48, 494.0, AMP[i]);
        u32 lc = eq_level_for(wc, EQ_BELL, 0), lb = eq_level_for(wb, EQ_BELL, 48);
        double dc = db_of_word(lc), db = db_of_word(lb);
        bool near = lc && lb && std::fabs(dc - db) <= 1.0;
        bool same = eq_strength(lc) == eq_strength(lb) && eq_strength(lb) == (u32)(i + 1);
        if (!near || !same) ok = false;
        std::snprintf(said + std::strlen(said), sizeof said - std::strlen(said), "%s%g: cut %.1f dB, boost %.1f dB, strength %u and %u", i ? "; " : "", AMP[i], dc, db, eq_strength(lc), eq_strength(lb));
    }
    check("V.", ok, "ochre's bell at -12 dB and at +12 dB on a sine at 494 Hz, amplitudes (of full scale) and the levels in dB below it: %s (within 1 dB, the strengths 1, 2, 3)", said);
    // V. linear in the sound (D-07): a doubled amplitude doubles the level.
    u32 a = eq_level_for(meter_word(1, EQ_BELL, 111, 48, 494.0, 0.02), EQ_BELL, 48), b = eq_level_for(meter_word(1, EQ_BELL, 111, 48, 494.0, 0.04), EQ_BELL, 48);
    double ratio = a ? (double)b / (double)a : 0.0;
    check("V.", ratio > 1.96 && ratio < 2.04, "a doubled amplitude doubles the level: %u and %u, ratio %.4f (within 2 percent)", a, b, ratio);
    // V. only the bell and the two shelves are compensated: nothing for a cut, the notch or the band-pass, at any gain.
    bool plain = true;
    static const u32 PLAIN[] = { EQ_HP6, EQ_HP12, EQ_HP24, EQ_HP36, EQ_LP6, EQ_LP12, EQ_LP24, EQ_LP36, EQ_NOTCH, EQ_BPASS };
    for (u32 i = 0; i < sizeof PLAIN / sizeof PLAIN[0]; ++i)
        for (u32 g = 0; g < (u32)EQ_GAINS; ++g)
            if (eq_level_for(5000000u, PLAIN[i], g) != eq_level_for(5000000u, PLAIN[i], EQ_GAIN_ZERO) || eq_level_for(5000000u, PLAIN[i], g) != (5000000u >> 8) * 256u) plain = false;
    bool gain_kinds = eq_level_for(5000000u, EQ_BELL, 0) > eq_level_for(5000000u, EQ_BELL, EQ_GAIN_ZERO) && eq_level_for(5000000u, EQ_LSHELF, 0) > eq_level_for(5000000u, EQ_LSHELF, 30) &&
                      eq_level_for(5000000u, EQ_HSHELF, 0) > eq_level_for(5000000u, EQ_HSHELF, EQ_GAIN_ZERO) && eq_level_for(5000000u, EQ_BELL, 48) == eq_level_for(5000000u, EQ_BELL, EQ_GAIN_ZERO);
    check("V.", plain && gain_kinds, "a cut, the notch and the band-pass are not compensated at any gain (%s); the bell and the shelves are, below 0 dB only (%s)", plain ? "yes" : "NO", gain_kinds ? "yes" : "NO");
    // V. the word is held, and the level stays below 2^30 (the biggest word at the biggest compensation).
    check("V.", eq_level_for(0xFFFFFFFFu, EQ_BELL, 0) == ((u32)EQ_LEVEL_MOST >> 8) * (u32)EQ_COMP_Q8[24] && eq_level_for(0xFFFFFFFFu, EQ_BELL, 0) < (1u << 30),
          "the biggest word at the biggest cut is held: level %u (below 2^30 = %u)", eq_level_for(0xFFFFFFFFu, EQ_BELL, 0), 1u << 30);
    // V. eq_db_of: 3 dB steps below full scale.
    check("V.", eq_db_of(1u << 26) == 0 && eq_db_of(3u << 24) == -3 && eq_db_of(1u << 25) == -6 && eq_db_of(1u << 18) == -48 && eq_db_of(0) == -99 && eq_db_of(0x40000000u) == 0,
          "eq_db_of gives %d at 2^26, %d at 3 x 2^24, %d at 2^25, %d at 2^18, %d at 0 (want 0, -3, -6, -48, -99)", eq_db_of(1u << 26), eq_db_of(3u << 24), eq_db_of(1u << 25), eq_db_of(1u << 18), eq_db_of(0));
}

// One frame for band 0 and the others given: the words, the kind of each a bell at 0 dB (not compensated).
static void step_words(EqReactAll& r, const u32 w[4], u32 ms) {
    EqReactIn in[4];
    for (u32 b = 0; b < 4u; ++b) { in[b].word = w[b]; in[b].kind = EQ_BELL; in[b].gain = EQ_GAIN_ZERO; in[b].off = 0; }
    eq_react_step(r, in, ms);
}

static void step_word(EqReactAll& r, u32 word, u32 ms) {
    const u32 w[4] = { word, 0, 0, 0 };
    step_words(r, w, ms);
}

static void checks_motion() {
    // M. the fall-off: from full scale with words of 0, below -36 dB after 14 to 16 frames of 17 ms (D-11).
    EqReactAll r;
    eq_react_clear(r);
    step_word(r, 1u << 26, 1000);
    u32 n = 0, at_start = r.band[0].level;
    double limit = 67108864.0 * std::pow(10.0, -36.0 / 20.0);
    for (u32 k = 1; k <= 40u && n == 0; ++k) {
        step_word(r, 0, 1000u + 17u * k);
        if ((double)r.band[0].level < limit) n = k;
    }
    check("M.", at_start == (1u << 26) && n >= 14u && n <= 16u, "from the level %u (full scale) with words of 0 the level is below -36 dB (%.0f) after %u frames of 17 ms (want 14 to 16, about a quarter second)", at_start, limit, n);
    // M. a long gap: at most EQ_DECAY_MOST falls, and one tick.
    eq_react_clear(r);
    step_word(r, 1u << 26, 1000);
    u32 want = 1u << 26;
    for (u32 i = 0; i < (u32)EQ_DECAY_MOST; ++i) want -= want >> 2;
    step_word(r, 0, 1600);
    check("M.", r.band[0].level == want && r.band[0].phase == 1u && r.frame_at == 1600u, "a gap of 600 ms falls %d times only: level %u (want %u), and steps one tick: phase %u (want 1)", (int)EQ_DECAY_MOST, r.band[0].level, want, r.band[0].phase);
    // M. a steady strong level: phases 1, 2, 3, 0 on ticks of 120 ms exactly, a loop every 480 ms; none a ms early.
    eq_react_clear(r);
    int changes = 0;
    bool exact = true;
    u32 phase = 0;
    for (u32 ms = 5000; ms <= 7000u; ++ms) {
        step_word(r, 1u << 26, ms);
        if (r.band[0].phase != phase) {
            static const u32 SEQ[4] = { 1, 2, 3, 0 };
            if (r.band[0].phase != SEQ[changes & 3] || ms != 5000u + 120u * (u32)(changes + 1)) exact = false;
            phase = r.band[0].phase;
            ++changes;
        }
    }
    check("M.", exact && changes == 16, "a steady full-scale word from 5000 ms: %d phase changes, each on its tick (5120, 5240, ... to the ms) in the order 1, 2, 3, 0: %s", changes, exact ? "yes" : "NO");
    // M. a loop that has begun finishes: the level falls to 0 just after the build begins; poses 2 and 3 are loop poses at strength 1, then REST for good.
    eq_react_clear(r);
    u32 ms = 10000;
    for (; r.band[0].phase == 0u && ms < 12000u; ++ms) step_word(r, (u32)EQ_T1 + (u32)EQ_T1 / 5u, ms);
    bool in_loop = true, rested = false, stayed = true;
    u32 seen_phase2 = 0, seen_phase3 = 0;
    for (u32 end = ms + 3000u; ms < end; ms += 5) {
        step_word(r, 0, ms);
        u32 pose = eq_pose_of(r.band[0]);
        if (r.band[0].phase == 2u || r.band[0].phase == 3u) {
            (r.band[0].phase == 2u ? seen_phase2 : seen_phase3) = 1;
            if (r.band[0].strength != 0u || pose < (u32)EQ_POSE_LOOP || pose > (u32)EQ_POSE_LOOP + 8u) in_loop = false;
        }
        if (r.band[0].phase == 0u) rested = true;
        else if (rested) stayed = false;
    }
    check("M.", in_loop && seen_phase2 && seen_phase3 && rested && stayed && r.band[0].phase == 0u && eq_pose_of(r.band[0]) == (u32)EQ_POSE_REST,
          "a loop that has begun finishes with the level at 0: phases 2 and 3 (seen %u %u) are loop poses at strength 1, then the band is at REST and stays there", seen_phase2, seen_phase3);
    // M. the clock wraps: from 0xFFFFFF00 a tick every 120 ms across 0.
    eq_react_clear(r);
    changes = 0;
    exact = true;
    phase = 0;
    for (u32 i = 0; i <= 2000u; ++i) {
        u32 now = 0xFFFFFF00u + i;
        step_word(r, 1u << 26, now);
        if (r.band[0].phase != phase) {
            if (i != 120u * (u32)(changes + 1)) exact = false;
            phase = r.band[0].phase;
            ++changes;
        }
    }
    check("M.", exact && changes == 16, "the clock from 0xFFFFFF00 across 0: %d ticks, each 120 ms after the last: %s", changes, exact ? "yes" : "NO");
    // M. a band's pose depends on its own level and the shared tick only: two bands with the same words show the same poses, and
    // stepping with the bands in the reverse order gives the same poses.
    EqReactAll fwd, rev;
    eq_react_clear(fwd);
    eq_react_clear(rev);
    bool same_poses = true, reversed = true;
    u32 seed = 12345;
    for (u32 ms2 = 20000; ms2 < 24000u; ms2 += 17) {
        seed = seed * 1103515245u + 12345u;
        u32 shaped = (seed >> 16) & 7u;                 // a level of 0, or from 2^19 to 2^26
        u32 w[4], rw[4];
        w[0] = w[1] = shaped ? (1u << (19u + shaped - 1u)) : 0u;
        seed = seed * 1103515245u + 12345u;
        w[2] = ((seed >> 16) & 3u) ? (1u << (20u + ((seed >> 20) & 3u))) : 0u;
        seed = seed * 1103515245u + 12345u;
        w[3] = ((seed >> 16) & 1u) ? (1u << 24) : 0u;
        for (u32 b = 0; b < 4u; ++b) rw[b] = w[3u - b];
        step_words(fwd, w, ms2);
        step_words(rev, rw, ms2);
        if (eq_pose_of(fwd.band[0]) != eq_pose_of(fwd.band[1])) same_poses = false;
        for (u32 b = 0; b < 4u; ++b) if (eq_pose_of(fwd.band[b]) != eq_pose_of(rev.band[3u - b])) reversed = false;
    }
    check("M.", same_poses && reversed, "two bands given the same words show the same poses (%s); the bands given in the reverse order show the same poses (%s), 235 frames", same_poses ? "yes" : "NO", reversed ? "yes" : "NO");
    // M. a frame at the same ms as the last one decays nothing and steps no tick.
    eq_react_clear(r);
    step_word(r, 1u << 26, 30000);
    step_word(r, 1u << 26, 30120);                       // the tick: phase 1
    u32 level_before = r.band[0].level, phase_before = r.band[0].phase, tick_before = r.tick_at, at_before = r.frame_at;
    step_word(r, 0, 30120);
    check("M.", r.band[0].level == level_before && r.band[0].phase == phase_before && phase_before == 1u && r.tick_at == tick_before && r.frame_at == at_before,
          "a frame at the same ms (30120) changes nothing: level %u (was %u), phase %u, tick_at %u", r.band[0].level, level_before, r.band[0].phase, r.tick_at);
    // M. a band whose word is 0 since the page came up has strength 0 and the rest pose, for a second.
    eq_react_clear(r);
    bool quiet = true;
    for (u32 ms3 = 40000; ms3 < 41000u; ms3 += 17) {
        step_word(r, 0, ms3);
        if (r.band[0].strength != 0u || r.band[0].level != 0u || eq_pose_of(r.band[0]) != (u32)EQ_POSE_REST) quiet = false;
    }
    check("M.", quiet, "a band whose word is 0 since the page came up has strength 0 and the rest pose, for 59 frames: %s", quiet ? "yes" : "NO");
}

// The masks in the middle of the page (x 124 to 367, above the ground line) by the band's stretch of it: blue x < 205, ochre 205 to
// 261, grey 262 to 309, red from 310.
static int middle_masks(u32 band) {
    static const int LEFT[5] = { 124, 205, 262, 310, 368 };
    int n = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (!c.is_box && c.x >= LEFT[band] && c.x < LEFT[band + 1] && c.y + c.h <= (int)EQ_GROUND_Y + 2 && c.y < 200) ++n;
    }
    return n;
}

static int ground_dashes() {
    int n = 0;
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if (c.is_box && c.y == (int)EQ_GROUND_Y && c.h == 1 && c.w == 2 && c.colour == EQ_UNIT_INK) ++n;
    }
    return n;
}

static void checks_states() {
    static const u32 index[4] = { 0, 0, 0, 0 };
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    EqReactAll react;
    eq_react_clear(react);
    // H. all four standing: each band's stretch of the middle has masks.
    EqPageIn page = page_at(steps, 0);
    EqAnimalsIn anim;
    eq_animals_fill(anim, page, index, react, 0);
    paint_scene(page, anim);
    int all_on[4] = { middle_masks(0), middle_masks(1), middle_masks(2), middle_masks(3) };
    check("H.", all_on[0] > 0 && all_on[1] > 0 && all_on[2] > 0 && all_on[3] > 0 && ground_dashes() == 38,
          "the four animals at rest paint masks in their stretches of the middle (%d %d %d %d) and the ground line is %d dashes", all_on[0], all_on[1], all_on[2], all_on[3], ground_dashes());
    // H. blue held off: no mask of blue's animal, the other three animals and the 38 dashes painted; also when its corner shows a
    // gain readout (D-13: whatever the corner shows).
    for (int with_readout = 0; with_readout < 2; ++with_readout) {
        page = page_at(steps, 0);
        page.band[0].off = 1;
        if (with_readout) { page.band[0].readout = EQ_READ_GAIN; page.band[0].gain = 36; }
        eq_animals_fill(anim, page, index, react, 0);
        paint_scene(page, anim);
        check("H.", middle_masks(0) == 0 && middle_masks(1) > 0 && middle_masks(2) > 0 && middle_masks(3) > 0 && ground_dashes() == 38 && anim.band[0].hidden == 1u && anim.band[1].hidden == 0u,
              "blue held off%s: %d masks of blue's animal, %d %d %d of the other three, %d dashes", with_readout ? " with a gain readout on its corner" : "", middle_masks(0), middle_masks(1), middle_masks(2), middle_masks(3), ground_dashes());
    }
    // H. any other band held off hides its own animal only.
    bool each = true;
    for (u32 b = 1; b < 4u; ++b) {
        page = page_at(steps, 0);
        page.band[b].off = 1;
        eq_animals_fill(anim, page, index, react, 0);
        paint_scene(page, anim);
        for (u32 o = 0; o < 4u; ++o) if ((middle_masks(o) == 0) != (o == b)) each = false;
    }
    check("H.", each, "ochre, grey or red held off hides that band's animal and no other: %s", each ? "yes" : "NO");
    // H. the effect switched off: no animal, SWITCHED OFF (11 masks on the bottom line) and the 38 dashes.
    page = page_at(steps, 0);
    page.effect_off = 1;
    EqReactAll busy = react;
    for (u32 b = 0; b < 4u; ++b) { busy.band[b].phase = 2; busy.band[b].strength = 3; }
    eq_animals_fill(anim, page, index, busy, 0);
    paint_scene(page, anim);
    int none = middle_masks(0) + middle_masks(1) + middle_masks(2) + middle_masks(3), words = 0;
    for (int i = 0; i < sink.count; ++i) { const Call& c = sink.calls[i]; if (!c.is_box && c.x >= 124 && c.x < 368 && c.y >= 200) ++words; }
    check("H.", none == 0 && words == 11 && ground_dashes() == 38 && anim.effect_off == 1u,
          "the effect switched off, the animals in their peak: %d animal masks, %d masks of SWITCHED OFF (want 11), %d dashes", none, words, ground_dashes());
    // F. a gain readout on a band whose kind has gain: the animal stands in its BIG pose, painted, and goes back to its loop at the end of the readout.
    EqReadout ro;
    eq_readout_set(ro, EQ_READ_GAIN, 1000);
    for (u32 b = 0; b < 4u; ++b) { busy.band[b].phase = 2; busy.band[b].strength = 2; }
    bool grows = true, back = true, painted = true;
    for (u32 b = 0; b < 4u; ++b) {
        page = page_at(steps, 0);                       // the kinds of the first settings: a shelf, two bells, a shelf: all with gain
        u32 id_ink = pose_of(eq_animal_of(b, 0), (u32)EQ_POSE_BIG).ink;
        page.band[b].readout = eq_readout_live(ro, 2499);
        eq_animals_fill(anim, page, index, busy, 2499);
        paint_scene(page, anim);
        if (anim.band[b].pose != (u32)EQ_POSE_BIG || id_ink == (unsigned short)EQ_SPRITE_NONE) grows = false;
        Box want;
        bool found = false;
        if (sprite_box((unsigned short)id_ink, EQ_SPOT_X[b], EQ_ANIMAL_FOOT_Y[eq_animal_of(b, 0)], want))
            for (int i = 0; i < sink.count; ++i) { const Call& c = sink.calls[i]; if (!c.is_box && c.x == want.x0 && c.y == want.y0 && c.w == want.x1 - want.x0 + 1) found = true; }
        if (!found) painted = false;
        page.band[b].readout = eq_readout_live(ro, 2500);   // 1500 ms after the last change: over
        eq_animals_fill(anim, page, index, busy, 2500);
        if (anim.band[b].pose != eq_pose_of(busy.band[b]) || anim.band[b].pose == (u32)EQ_POSE_BIG) back = false;
    }
    check("F.", grows && painted && back, "a gain readout live on each band's kind with gain (low shelf, bell, bell, high shelf) picks EQ_POSE_BIG and paints its ink (%s, %s); at the end of the readout (1500 ms) the loop pose again (%s)",
          grows ? "pose" : "NO", painted ? "mask" : "NO", back ? "yes" : "NO");
    // F. on a kind without gain the animal keeps its size: HP 12, notch, band-pass, low-pass, and a Q or type readout on a kind with gain.
    static const u32 NO_GAIN[4] = { EQ_HP12, EQ_NOTCH, EQ_BPASS, EQ_LP24 };
    bool keeps = true;
    for (u32 b = 0; b < 4u; ++b) {
        page = page_kinds(NO_GAIN, steps, 0);
        page.band[b].readout = EQ_READ_GAIN;
        eq_animals_fill(anim, page, index, busy, 2000);
        if (anim.band[b].pose != eq_pose_of(busy.band[b])) keeps = false;
    }
    for (u32 what = EQ_READ_Q; what <= (u32)EQ_READ_TYPE; ++what) {
        page = page_at(steps, 0);
        for (u32 b = 0; b < 4u; ++b) page.band[b].readout = what;
        eq_animals_fill(anim, page, index, busy, 2000);
        for (u32 b = 0; b < 4u; ++b) if (anim.band[b].pose != eq_pose_of(busy.band[b])) keeps = false;
    }
    check("F.", keeps, "a gain readout on a kind without gain (HP 12, notch, band-pass, LP 24), or a Q or type readout on a kind with gain, leaves the pose as the loop has it: %s", keeps ? "yes" : "NO");
    // F. with the effect off a gain readout shows no animal.
    page = page_at(steps, 0);
    page.effect_off = 1;
    page.band[0].readout = EQ_READ_GAIN;
    eq_animals_fill(anim, page, index, busy, 2000);
    paint_scene(page, anim);
    check("F.", middle_masks(0) + middle_masks(1) + middle_masks(2) + middle_masks(3) == 0, "the effect switched off with a gain readout live: no animal is painted");
}

// S. unpack: two cover bytes of 4 bits from every byte, the high half first, a level times 17.
static void checks_unpack() {
    static const unsigned char in[4] = { 0x0F, 0xF0, 0x81, 0x00 };
    static const unsigned char want[8] = { 0, 255, 255, 0, 136, 17, 0, 0 };
    unsigned char out[8];
    eq_unpack4(in, out, 8);
    bool ok = true;
    for (int i = 0; i < 8; ++i) if (out[i] != want[i]) ok = false;
    check("S. unpack:", ok, "0x0F 0xF0 0x81 0x00 give %d %d %d %d %d %d %d %d", out[0], out[1], out[2], out[3], out[4], out[5], out[6], out[7]);
}

int main(int argc, char** argv) {
    checks_numerals();
    checks_text();
    checks_placement();
    checks_corners();
    checks_adjacency();
    checks_off();
    checks_glyphs();
    checks_gain_readout();
    checks_q_type_readout();
    checks_animals();
    checks_roster();
    checks_drawn();
    checks_roster_painted();
    checks_whale();
    checks_tiger();
    checks_rabbit();
    checks_bird();
    checks_big();
    checks_pop();
    checks_five();
    checks_hedgehog();
    checks_cat_squirrel();
    checks_bat_butterfly();
    checks_roster_complete();
    checks_scene();
    checks_levels();
    checks_motion();
    checks_states();
    checks_unpack();
    checks_turn();
    if (argc == 3 && std::strcmp(argv[1], "--preview") == 0) preview(argv[2]);
    check("P.", scenes_seen > 0 && palette_faults == 0 && stray_pixels == 0,
          "over %d painted scenes every colour is one of the eight of the palette (%d faults) and every pixel outside the painted rectangles is 0 (%d strays)",
          scenes_seen, palette_faults, stray_pixels);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
