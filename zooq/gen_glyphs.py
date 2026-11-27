#!/usr/bin/env python3
"""Write eq_glyphs.h: the cover masks of the page's letters and numerals. Run it again after changing a number here.

  python3.12 -I gen_glyphs.py

The shapes are our own geometric drawings: straight lines and arcs of circles and ellipses, given below as points and
as centres, radii and angles. They are never traced from any device font or picture. Each glyph is rasterised here into
a block of cover bytes (0 none to 255 all of the colour) that the pack paints with the base's op1f_paint_mask, so the
unit does no drawing arithmetic of its own, and the Mac tests paint the very same bytes.

  NUMERAL_STROKE  the weight of the numerals' strokes in pixels: 1.0 is a full pixel line, less is a lighter one. It is
                  the one number to change to make the numerals thinner or heavier (The owner tunes it on the preview).
  LABEL_STROKE    the weight of the small faces' strokes (the LABEL capitals of 9 pixels and the UNIT capitals of 7): a
                  full hairline, so the small capitals stay legible. Separate from NUMERAL_STROKE.
  The MID face (capitals of 16 pixels: the resonance words and N/A, which stand in the numeral's place) takes
  NUMERAL_STROKE. EQ_COVER (all faces) must stay at most 20,000 bytes: the generator asserts it.
  COVER_FLOOR     a cover below this is dropped to 0.

Design units: the baseline stroke centre is y = 0 and the cap stroke centre y = 1, x from 0 at the left stroke centre.
A face of cap C pixels maps a design point to the pixel-centre coordinates x = 0.5 + X (C - 1) and y = (C - 0.5) - Y
(C - 1), measured from the face's top row. Every stem, bar, stroke end and arc extreme is snapped to a pixel centre
(floor(v) + 0.5), so a horizontal or vertical stroke is one single row or column at the face's peak cover.

  EqGlyph  at: where its cover starts in EQ_COVER; w, h: the ink's box (cover rows of w bytes); dx: the ink's left edge
           from the pen; dy: the ink's top from the baseline (negative: above it); adv: how far the pen moves on.
  EqFace   glyph, index: character c (32 to 127) at c - 32 holds its glyph's number + 1, 0 when the face lacks it;
           cap: the cap height in pixels; space: how far the pen moves for a character the face lacks.
"""
import math
import os

NUMERAL_STROKE = 0.7
assert 0.4 <= NUMERAL_STROKE <= 1.0
LABEL_STROKE = 1.0
assert 0.4 <= LABEL_STROKE <= 1.0
COVER_FLOOR = 8
DOT_STROKE = 2.4            # the dot of a numeral is a small disc: a point drawn with this weight, capped at the peak


def snap(v):
    return math.floor(v + 1e-9) + 0.5


class Map:
    """Design units to pixel-centre coordinates of a face of cap `cap` pixels."""

    def __init__(self, cap):
        self.cap = cap
        self.s = cap - 1

    def x(self, X):
        return snap(0.5 + X * self.s)

    def y(self, Y):
        return snap(self.cap - 0.5 - Y * self.s)


def arc(L, R, T, B, a0, a1, step=10.0):
    """Points on the ellipse whose left, right, top and bottom extremes are L, R, T, B, from angle a0 to a1 in degrees
    (0 right, 90 up, counterclockwise on the screen), a segment at most `step` degrees."""
    cx, cy = (L + R) / 2.0, (T + B) / 2.0
    rx, ry = (R - L) / 2.0, (B - T) / 2.0
    n = max(1, int(math.ceil(abs(a1 - a0) / step - 1e-9)))
    pts = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        pts.append((cx + rx * math.cos(a), cy - ry * math.sin(a)))
    return pts


def stroke(points, weight=None):
    return (points, weight)


# ---------------------------------------------------------------- the BIG face: digits, dot, plus and minus

BIG_CAP = 30
BIG_WIDTH = 0.62            # the digits' design width: 19 pixels of ink at cap 30, its middle column on a pixel centre
BIG_GAP = 5                 # pixels of space after a glyph's ink


def big_glyphs(m):
    L, R, T, B = m.x(0), m.x(BIG_WIDTH), m.y(1), m.y(0)
    M = m.x(BIG_WIDTH / 2.0)
    mid = m.y(0.5)
    d = R - L                                  # the width between the outer stroke centres
    g = {}
    # 0: a stadium, two half circles and two straight sides.
    top = arc(L, R, T, T + d, 180, 0)
    bottom = arc(L, R, B - d, B, 0, -180)
    g['0'] = [stroke(top + bottom + [top[0]])]
    # 1: a stem on the middle column and a short flag at its top.
    g['1'] = [stroke([(M - 6, T + 6), (M, T), (M, B)])]
    # 2: a bowl over, the diagonal down to the bottom left, the base.
    bowl = arc(L, R, T, m.y(0.45), 160, -45)
    g['2'] = [stroke(bowl + [(L, B), (R, B)])]
    # 3: two bowls, the lower a little wider, meeting on the middle row.
    g['3'] = [stroke(arc(L + 1, R - 1, T, mid, 155, -90) + arc(L, R, mid, B, 90, -155))]
    # 4: the stem, the diagonal, the bar.
    sx = m.x(0.45)
    bar = m.y(0.3)
    g['4'] = [stroke([(sx, B), (sx, T), (L, bar), (R, bar)])]
    # 5: the bar, the short side down, the bowl.
    g['5'] = [stroke([(R - 1, T), (L + 3, T), (L + 2, m.y(0.58))] + arc(L, R, m.y(0.58), B, 150, -150))]
    # 6: the hook over from the top right down the left side, and a round bowl under it.
    six = [stroke(arc(L, R, T, T + 24, 50, 180) + [(L, B - d / 2.0)]), stroke(arc(L, R, B - d, B, 90, 90 - 360))]
    g['6'] = six
    # 9: the 6 turned half a turn about the middle of the glyph.
    g['9'] = [stroke([(L + R - x, T + B - y) for x, y in pts], w) for pts, w in six]
    # 7: the bar over, the diagonal down to the left.
    g['7'] = [stroke([(L, T), (R, T), (m.x(0.15), B)])]
    # 8: two rings meeting on the middle row.
    g['8'] = [stroke(arc(L + 1, R - 1, T, mid, 90, 90 - 360)), stroke(arc(L, R, mid, B, 90, 90 - 360))]
    # the dot: a small disc on the baseline rows.
    g['.'] = [stroke([(L + 1, B - 1)], DOT_STROKE)]
    # minus and plus, on the middle row of the digits.
    ym = m.y(0.52)
    g['-'] = [stroke([(m.x(0.1), ym), (R - 3, ym)])]
    g['+'] = [stroke([(m.x(0.1), ym), (R - 3, ym)]), stroke([(M, ym - 6), (M, ym + 6)])]
    g[' '] = []
    return g


# ---------------------------------------------------------------- the small faces: capitals (LABEL, UNIT) and a few digits

LABEL_CAP, UNIT_CAP = 9, 7
SMALL_GAP = 2               # pixels of space after a glyph's ink, in both small faces
MID_CAP = 16                # the medium face: the resonance words and N/A, on the numeral's baseline (D-10)
MID_GAP = 3


def corner_tl(l, t, r):
    return arc(l, l + 2 * r, t, t + 2 * r, 180, 90)


def corner_tr(rt, t, r):
    return arc(rt - 2 * r, rt, t, t + 2 * r, 90, 0)


def corner_br(rt, b, r):
    return arc(rt - 2 * r, rt, b - 2 * r, b, 0, -90)


def corner_bl(l, b, r):
    return arc(l, l + 2 * r, b - 2 * r, b, -90, -180)


def ring(l, rt, t, b, r):
    pts = corner_tl(l, t, r) + corner_tr(rt, t, r) + corner_br(rt, b, r) + corner_bl(l, b, r)
    return pts + [pts[0]]


def small_shape(ch, m, wd, r):
    """The strokes of one capital or digit of a small face. wd: the distance between its outer stroke centres in pixels
    (an even one has its middle stem on a pixel centre); r: the radius of its rounded corners in pixels."""
    L, T, B = m.x(0), m.y(1), m.y(0)
    R = L + wd
    mid = snap((T + B) / 2.0)           # a bar on a pixel centre: of the odd caps' middle row, and of the even cap's upper one
    M = L + wd // 2
    h = int(B - T)
    rev = lambda pts: pts[::-1]
    c_tr, c_tl, c_bl, c_br = corner_tr(R, T, r), corner_tl(L, T, r), corner_bl(L, B, r), corner_br(R, B, r)
    if ch == 'A':
        yb = B - h * 3 // 8
        t = (B - yb) / float(B - T)
        return [stroke([(L, B), (M, T), (R, B)]), stroke([(L + (M - L) * t, yb), (R - (R - M) * t, yb)])]
    if ch == 'B':
        ru = R - 1
        s1 = [(L, B), (L, T), (ru - r, T)] + corner_tr(ru, T, r) + [(ru, mid - r)] + corner_br(ru, mid, r) + [(L, mid)]
        s2 = [(L, mid), (R - r, mid)] + arc(R - 2 * r, R, mid, mid + 2 * r, 90, 0) + [(R, B - r)] + c_br + [(L, B)]
        return [stroke(s1), stroke(s2)]
    if ch == 'C':
        return [stroke(rev(c_tr) + rev(c_tl) + rev(c_bl) + rev(c_br))]
    if ch == 'D':
        return [stroke([(L, B), (L, T), (R - r, T)] + c_tr + [(R, B - r)] + c_br + [(L, B)])]
    if ch == 'E':
        return [stroke([(R, T), (L, T), (L, B), (R, B)]), stroke([(L, mid), (R - 1, mid)])]
    if ch == 'F':
        return [stroke([(R, T), (L, T), (L, B)]), stroke([(L, mid), (R - 1, mid)])]
    if ch == 'G':
        return [stroke(rev(c_tr) + rev(c_tl) + rev(c_bl) + rev(c_br) + [(R, mid), (M, mid)])]
    if ch == 'H':
        return [stroke([(L, T), (L, B)]), stroke([(R, T), (R, B)]), stroke([(L, mid), (R, mid)])]
    if ch == 'I':
        sw = wd // 2
        return [stroke([(M, T), (M, B)]), stroke([(M - sw, T), (M + sw, T)]), stroke([(M - sw, B), (M + sw, B)])]
    if ch == 'K':
        return [stroke([(L, T), (L, B)]), stroke([(R, T), (L, mid), (R, B)])]
    if ch == 'L':
        return [stroke([(L, T), (L, B), (R, B)])]
    if ch == 'M':
        return [stroke([(L, B), (L, T), (M, T + h * 5 // 8), (R, T), (R, B)])]
    if ch == 'N':
        return [stroke([(L, B), (L, T), (R, B), (R, T)])]
    if ch == 'R':
        return [stroke([(L, B), (L, T), (R - r, T)] + c_tr + [(R, mid - r)] + corner_br(R, mid, r) + [(L, mid)]),
                stroke([(M, mid), (R, B)])]
    if ch == 'X':
        return [stroke([(L, T), (R, B)]), stroke([(R, T), (L, B)])]
    if ch == '/':
        return [stroke([(R, T), (L, B)])]
    if ch == 'O':
        return [stroke(ring(L, R, T, B, r))]
    if ch == 'P':
        return [stroke([(L, B), (L, T), (R - r, T)] + c_tr + [(R, mid - r)] + corner_br(R, mid, r) + [(L, mid)])]
    if ch == 'Q':
        return [stroke(ring(L, R, T, B, r)), stroke([(R - 2, B - 2), (R, B)])]
    if ch == 'S':
        return [stroke(rev(c_tr) + rev(c_tl) + [(L, mid - r)] + arc(L, L + 2 * r, mid - 2 * r, mid, 180, 270) + [(R - r, mid)] +
                       arc(R - 2 * r, R, mid, mid + 2 * r, 90, 0) + [(R, B - r)] + c_br + c_bl)]
    if ch == 'T':
        return [stroke([(L, T), (R, T)]), stroke([(M, T), (M, B)])]
    if ch == 'W':
        q = wd // 3
        return [stroke([(L, T), (L + q, B), (M, T + h * 3 // 8), (R - q, B), (R, T)])]
    if ch == 'Z':
        return [stroke([(L, T), (R, T), (L, B), (R, B)])]
    if ch == '1':
        return [stroke([(M - 2, T + 2), (M, T), (M, B)])]
    if ch == '2':
        return [stroke(c_tl + c_tr + [(R, mid - 1), (L, B), (R, B)])]
    if ch == '3':
        s1 = c_tl + c_tr + [(R, mid - r)] + corner_br(R, mid, r) + [(L + 2, mid)]
        s2 = [(L + 2, mid), (R - r, mid)] + arc(R - 2 * r, R, mid, mid + 2 * r, 90, 0) + [(R, B - r)] + c_br + c_bl
        return [stroke(s1), stroke(s2)]
    if ch == '4':
        sx, bar = R - 2, B - h * 3 // 8
        return [stroke([(sx, B), (sx, T), (L, bar), (R, bar)])]
    if ch == '6':
        return [stroke(rev(c_tr) + rev(c_tl) + [(L, B - r)]), stroke(ring(L, R, T + h * 3 // 8, B, r))]
    raise KeyError(ch)


def small_glyphs(chars, width, wider, r):
    """A builder for a small face: `chars` its characters, `width` the default stroke-centre width, `wider` a table of
    per-glyph widths (the one place a glyph that reads poorly at this size is adjusted; the drawing stays our own)."""
    def build(m):
        g = {}
        for ch in chars:
            g[ch] = [] if ch == ' ' else small_shape(ch, m, wider.get(ch, width), r)
        return g
    return build


class Face:
    def __init__(self, name, cap, weight, stroke_name, space, gap, build):
        self.name, self.cap, self.weight, self.stroke_name, self.space, self.gap, self.build = \
            name, cap, weight, stroke_name, space, gap, build


FACES = [Face('BIG', BIG_CAP, NUMERAL_STROKE, 'NUMERAL_STROKE', 12, BIG_GAP, big_glyphs),
         Face('LABEL', LABEL_CAP, LABEL_STROKE, 'LABEL_STROKE', 4, SMALL_GAP,
              small_glyphs(' ABCDEFGHILNOPSTW12346', 5, {'A': 6, 'T': 6, 'I': 4, 'W': 10, 'O': 6, '1': 4}, 2)),
         Face('UNIT', UNIT_CAP, LABEL_STROKE, 'LABEL_STROKE', 3, SMALL_GAP,
              small_glyphs(' BCDEFHIKOQSTWZ', 4, {'I': 2, 'W': 8}, 1)),
         # MID stands in the numeral's place for the resonance words and N/A, so it takes the numerals' weight.
         Face('MID', MID_CAP, NUMERAL_STROKE, 'NUMERAL_STROKE', 8, MID_GAP,
              small_glyphs(' ADEFGILMNORSTX/', 9, {'A': 10, 'M': 11, 'T': 10, 'X': 10, 'G': 10, 'O': 10, 'I': 6, '/': 6, 'E': 8, 'F': 8, 'L': 8}, 3))]


# ---------------------------------------------------------------- the rasteriser

def cover_of(distance, weight):
    c = max(0.0, min(1.0, weight / 2.0 + 0.5 - distance))
    return int(c * 255 + 0.5)


def peak_of(weight):
    return cover_of(0.0, weight)


def seg_distance(px, py, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    l2 = dx * dx + dy * dy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - a[0]) * dx + (py - a[1]) * dy) / l2))
    return math.hypot(px - (a[0] + t * dx), py - (a[1] + t * dy))


def rasterise(strokes, face):
    """The glyph's cover, trimmed to its ink: (w, h, dx, dy, rows) with dx from the pen and dy from the baseline."""
    peak = peak_of(face.weight)
    pts = [p for s, _ in strokes for p in s]
    if not pts:
        return (0, 0, 0, 0, [])
    reach = 3
    x0, x1 = int(math.floor(min(p[0] for p in pts))) - reach, int(math.ceil(max(p[0] for p in pts))) + reach
    y0, y1 = int(math.floor(min(p[1] for p in pts))) - reach, int(math.ceil(max(p[1] for p in pts))) + reach
    cells = {}
    for j in range(y0, y1 + 1):
        for i in range(x0, x1 + 1):
            best = 0
            for s, weight in strokes:
                w = face.weight if weight is None else weight
                if len(s) == 1:
                    dist = math.hypot(i + 0.5 - s[0][0], j + 0.5 - s[0][1])
                else:
                    dist = min(seg_distance(i + 0.5, j + 0.5, a, b) for a, b in zip(s, s[1:]))
                best = max(best, cover_of(dist, w))
            best = min(best, peak)
            if best < COVER_FLOOR:
                best = 0
            if best:
                cells[(i, j)] = best
    cols = [i for i, _ in cells]
    rows = [j for _, j in cells]
    c0, c1, r0, r1 = min(cols), max(cols), min(rows), max(rows)
    assert r0 >= 0 and r1 <= face.cap - 1, "ink outside the cap rows: rows %d to %d of %d" % (r0, r1, face.cap)
    w, h = c1 - c0 + 1, r1 - r0 + 1
    out = [[cells.get((c0 + i, r0 + j), 0) for i in range(w)] for j in range(h)]
    return (w, h, c0, r0 - face.cap, out)


# ---------------------------------------------------------------- the header

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    cover = []
    comments = []                      # (offset, text) to print before the bytes at that offset
    face_lines = []
    glyph_count = 0
    face_info = []
    for face in FACES:
        glyphs = face.build(Map(face.cap))
        chars = sorted(glyphs)
        index = [0] * 96
        rows = []
        for n, ch in enumerate(chars):
            assert 32 <= ord(ch) < 128
            w, h, dx, dy, data = rasterise(glyphs[ch], face)
            assert -128 <= dx <= 127 and -128 <= dy <= 127 and dy >= -face.cap and dy + h <= 0
            at = len(cover)
            if w:
                comments.append((at, "%s %s: %d x %d, dx %d, dy %d" % (face.name, repr(ch), w, h, dx, dy)))
                for r in data:
                    cover.extend(r)
                adv = dx + w + face.gap
            else:
                adv = face.space
            assert adv <= 255
            rows.append("    { %du, %d, %d, %d, %d, %d }, // %s" % (at, w, h, adv, dx, dy, repr(ch)))
            index[ord(ch) - 32] = n + 1
            glyph_count += 1
        face_info.append((face, rows, index))
    lines = ["// Made by gen_glyphs.py: do not edit by hand.", "#pragma once", "",
             "// The shapes are our own stroke drawings (lines and arcs of our own), never traced from any device font or picture.",
             "// A glyph's cover is w x h bytes, row by row from the top, 0 none to 255 all of the colour.", ""]
    lines.append("struct EqGlyph { unsigned at; unsigned char w, h, adv; signed char dx, dy; };")
    lines.append("struct EqFace { const EqGlyph* glyph; const unsigned char* index; unsigned char cap, space; };")
    lines.append("")
    enums = []
    for face in FACES:
        enums.append("EQ_%s_CAP = %d" % (face.name, face.cap))
        enums.append("EQ_%s_PEAK = %d" % (face.name, peak_of(face.weight)))
    lines.append("enum { " + ", ".join(enums) + " };")
    for face in FACES:
        lines.append("// %s: stroke weight %s (%s in gen_glyphs.py), peak cover %d" % (face.name, repr(face.weight), face.stroke_name, peak_of(face.weight)))
    lines.append("")
    lines.append("static const unsigned char EQ_COVER[%d] = {" % len(cover))
    at = 0
    names = dict(comments)
    while at < len(cover):
        if at in names:
            lines.append("    // " + names[at])
        stop = min([o for o, _ in comments if o > at] + [len(cover)])
        for i in range(at, stop, 16):
            lines.append("    " + ", ".join("%d" % v for v in cover[i:min(i + 16, stop)]) + ",")
        at = stop
    lines.append("};")
    lines.append("")
    for face, rows, index in face_info:
        lines.append("static const EqGlyph EQ_%s_GLYPHS[%d] = {" % (face.name, len(rows)))
        lines.extend(rows)
        lines.append("};")
        lines.append("static const unsigned char EQ_%s_INDEX[96] = {" % face.name)
        for i in range(0, 96, 16):
            lines.append("    " + ", ".join("%d" % v for v in index[i:i + 16]) + ",")
        lines.append("};")
        lines.append("static const EqFace EQ_FACE_%s = { EQ_%s_GLYPHS, EQ_%s_INDEX, EQ_%s_CAP, %d };" % (face.name, face.name, face.name, face.name, face.space))
        lines.append("")
    with open(os.path.join(here, "eq_glyphs.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines).rstrip("\n") + "\n")
    print("wrote eq_glyphs.h: %d glyphs, %d cover bytes (EQ_COVER limit 20000)" % (glyph_count, len(cover)))
    assert len(cover) <= 20000, "EQ_COVER above 20,000 bytes"


if __name__ == "__main__":
    main()
