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

int main(int argc, char** argv) {
    checks_numerals();
    if (argc == 3 && std::strcmp(argv[1], "--preview") == 0) preview(argv[2]);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
