// Tests of eq_page.h (and the glyphs of eq_glyphs.h) on a computer, through a sink that blends into a picture with the
// base's own rule. Not part of the pack. A passing run says the page's code and numbers are as written; it does not say
// the page looks right or works on the unit.
//
//   clang++ -std=c++14 -O2 -Wall -o /tmp/eq_page_tests tests_page.cpp && /tmp/eq_page_tests
//   /tmp/eq_page_tests --preview DIR      also writes DIR/rest.ppm and DIR/rest@2x.ppm (DIR: the session's scratch
//                                         folder, never inside a repository)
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

static u32 held(int v, u32 least, u32 most) { return v < (int)least ? least : v > (int)most ? most : (u32)v; }

// A page of the four bands at the given heard values (steps; a heard value outside a band's range is held to it, as the
// pack's paint() does before eq_hz_of), or with nothing heard when `heard` is 0.
static EqPageIn page_at(const int steps[4], const u32 heard[4]) {
    EqPageIn page;
    page.effect_off = 0;
    for (u32 b = 0; b < 4u; ++b) {
        EqCornerIn& c = page.band[b];
        c.kind = EQ_BELL; c.q = 1; c.gain = EQ_GAIN_ZERO; c.off = 0; c.readout = 0;
        c.heard = heard ? heard[b] : 1u;
        c.hz = c.heard ? eq_hz_of(held(steps[b], STEP_LEAST[b], STEP_MOST[b])) : 0u;
    }
    return page;
}

static void paint(const EqPageIn& page) {
    sink.reset();
    eq_paint_page(sink, page);
}

// The ink of the masks in one corner of the page: the region a corner's numeral stands in.
struct Ink { int any, x0, y0, x1, y1, masks, boxes; };   // x1 and y1 exclusive

static Ink ink_of(u32 band) {
    Ink k = { 0, 0, 0, 0, 0, 0, 0 };
    u32 right = eq_corner_right(band), bottom = eq_corner_bottom(band);
    for (int i = 0; i < sink.count; ++i) {
        const Call& c = sink.calls[i];
        if ((c.x >= (int)EQ_MIDDLE_X) != (right != 0) || (c.y >= 120) != (bottom != 0)) continue;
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

static void preview(const char* dir) {
    int steps[4] = { STEP_FIRST[0], STEP_FIRST[1], STEP_FIRST[2], STEP_FIRST[3] };
    paint(page_at(steps, 0));
    char one[512], two[512];
    std::snprintf(one, sizeof one, "%s/rest.ppm", dir);
    std::snprintf(two, sizeof two, "%s/rest@2x.ppm", dir);
    bool ok = write_ppm(one, 1) && write_ppm(two, 2);
    check("P.", ok, "preview written to %s and %s", one, two);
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
        Ink k = ink_of(b);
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
        Ink k = ink_of(b);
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
            Ink ink = ink_of(b);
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
        Ink ink = ink_of(b);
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

static const unsigned char* cover_of(const EqGlyph* g) { return EQ_COVER + g->at; }

static void checks_glyphs() {
    // G. the BIG glyphs: inside the cap rows; a crisp stem on the 1; the 0's arcs touch the first and last rows at the
    // peak; no cover above the peak; a lighter stroke than a full pixel. These hold for any NUMERAL_STROKE from 0.4 to 1.0.
    bool inside = true;
    int glyphs = 0;
    for (int c = 32; c < 128; ++c) {
        const EqGlyph* g = eq_glyph(EQ_FACE_BIG, (char)c);
        if (!g) continue;
        ++glyphs;
        if (g->dy < -(int)EQ_BIG_CAP || (int)g->dy + (int)g->h > 0) inside = false;
    }
    check("G.", inside, "all %d BIG glyphs lie within the cap rows (dy >= -%d, dy + h <= 0)", glyphs, (int)EQ_BIG_CAP);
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
    check("G.", most == (unsigned)EQ_BIG_PEAK, "the highest cover byte of the table is %u, the BIG peak %d", most, (int)EQ_BIG_PEAK);
    check("G.", (int)EQ_BIG_PEAK < 255, "the BIG peak is %d, below 255: a stroke lighter than a full pixel", (int)EQ_BIG_PEAK);
}

int main(int argc, char** argv) {
    checks_numerals();
    checks_text();
    checks_placement();
    checks_glyphs();
    if (argc == 3 && std::strcmp(argv[1], "--preview") == 0) preview(argv[2]);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
