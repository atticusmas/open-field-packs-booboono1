#!/usr/bin/env python3
"""TE's letters on the Mac: the OP-1 Field's own font, set and drawn as the unit's op1f_text does, for previews.

The font is in a copy of the unit's own screen pictures (its content/display, copied off the unit, read only):
  op_font_34.svg   an Illustrator drawing; every glyph is a node whose id is one character (Illustrator writes '&' as
                   _x26_ and may add a suffix like _1_): 68 of them. The letters are strokes. The small letters a-z
                   are the ones the unit shows for every text; the drawing's capitals are icons (ICONS).
  kerntable.json   pair kerning, in the drawing's units: {"kerntable": {"at": -3.5, ...}}.
Nothing of them is copied anywhere: this module reads them at run time, from the folder in the environment's
TEFONT_DIR (or the path the caller names).

How op1f_text sets the 34 font, measured off the unit's screenshots (2026-11-23: two pack pages of the author's;
`tefont.py check` measures it again):
  - Size: 0.75 of the drawing. A letter 20 units tall is 15 px: the 34 font drawn as if it were 25.5.
  - Place: the first glyph's box-left (its left stroke's centre) on the placeholder's x; the letters' top stroke's
    centre 1 px below the placeholder's y, their foot's 16 px below.
  - Spacing, in whole pixels: each glyph is a picture of its own, from the pixel left of its box to the pixel its
    stroke reaches on the right, and the next one starts a pixel after it. Advance = ceil(width x 0.75 + 0.75) + 2
    + kerning x 0.75 rounded; a space advances 11 px. (A box a hair over a pixel, the 's' at 15.003 units, does not
    take one more.) This gives every one of the 64 glyphs on the two pages its column exactly.
  - Box: the glyph's strokes' extent, and the yellow rect a punctuation glyph holds (its cell: '.' is 5 units wide,
    '_' 11). The hidden group "frames" holds spare cells of 5, 10 and 15 units off the drawing; no glyph's, unread.
  - Strokes 1.5 px (2 units, whatever the file says), square caps, miter joins; a dot (the file's small circle
    outlined in grey) 0.8 units bigger in radius; anti-aliased by area, alpha = coverage ** 0.85.
  - The screen is RGB565: each channel cut to 5, 6, 5 bits; screenshots read it back as v * 255 // 31 (or 63).
  Error, the text drawn on black with rgb565 against the shot, mean |difference| per channel (0-255) in each text's
  window: about 1.2 on meter's page (1.5 on cedar's, in brighter letters); the stand-in letters were about 27.

    import tefont
    f = tefont.font()                                     # the unit's font, parsed once
    f.width('bar . beat')                                 # px, at the unit's size: stroke centre to stroke centre
    f.draw(image, 'meter', 24, 2, '#5A6573')              # onto a Pillow image, (24, 2) the placeholder's top-left
    f.draw(image, 'meter', 24, 2, '#5A6573', zoom=2)      # the same on a 2x picture (the layout stays the unit's)
    f.overlay('meter', '#5A6573').save('meter.png')       # a transparent PNG of the text alone
    strokes_d, fills_d = f.path_data('meter', 24, 2)      # SVG path data: strokes f.stroke_px() wide, and fills
    f.svg('meter', 24, 2, '#5A6573')                      # ready SVG <path> elements
  python3 tools/tefont.py 'bar . beat' out.png [colour] [zoom]     a PNG overlay
Only the pictures need Pillow; the layout and the SVG are the standard library's.
"""
import json, math, os, re, sys
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
DISPLAY = Path(os.environ.get('TEFONT_DIR') or HERE.parent / 'unit' / 'display')

# How the unit's op1f_text draws the 34 font: measured off the unit's screenshots (two pack pages, the stock BPM page's
# labels for the size). See the docstring above and check().
CALIBRATION = {
    'scale': 0.75,          # px per unit of the drawing: a letter 20 units tall is 15 px
    'stroke': 2.0,          # the strokes' width as drawn, in units of the drawing (1.5 px at 0.75), whatever the file says
    'reach': 2.0,           # the stroke the layout allows for, units: half of it on each side of a glyph's box
    'dx': 0.0,              # the first glyph's box left (its left stroke's centre), from the placeholder's x, px
    'dy': 1.0,              # the letters' top (the top stroke's centre), from the placeholder's y, px
    'margin': 2,            # whole px between two glyphs' own pictures (see layout())
    'space': 10.0,          # a space's width, units: 11 px of advance at 0.75
    'gamma': 0.85,          # coverage to alpha: alpha = coverage ** gamma (the unit's edges are a little fuller)
    'join': 'miter',        # the strokes' joins: 'miter' (SVG's own, limit 4) or 'round'
    'dot': 0.8,             # a filled dot's radius is grown by this many units (the file outlines it in a light grey)
}

UNITS_TALL = 20.0           # every letter of the 34 font is 20 units from its top stroke to its foot
ICONS = {'A': 'an envelope', 'D': 'a dial', 'F': 'fx in a box', 'M': 'level bars', 'P': 'play', 'Q': 'four dots',
         'S': 'a wave', 'T': 'a tape\'s reels'}   # the drawing's capitals: TE's icons, not letters


def _num_list(s):
    return [float(v) for v in re.findall(r'[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?', s)]


def _cubic(p0, p1, p2, p3, n):
    out = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        out.append((u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0],
                    u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]))
    return out


def _steps(*pts):
    """How many straight pieces a curve becomes: about one per half unit of its control polygon, 2 to 24."""
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    return max(2, min(24, int(length * 2)))


def parse_path(d):
    """SVG path data to subpaths: [(points, closed)], curves made straight pieces. M L H V C S Q T Z, both cases."""
    toks = re.findall(r'[MmLlHhVvCcSsQqTtZzAa]|[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?', d)
    subs, pts = [], []
    x = y = sx = sy = 0.0
    cmd, prev_ctrl, prev_cmd = None, None, None
    i = 0

    def take(n):
        nonlocal i
        v = [float(t) for t in toks[i:i + n]]
        i += n
        return v
    while i < len(toks):
        t = toks[i]
        if t.isalpha():
            cmd = t
            i += 1
            if cmd in 'Zz':
                if pts:
                    subs.append((pts, True))
                pts = []
                x, y = sx, sy
                prev_cmd = cmd
                continue
        rel = cmd.islower()
        c = cmd.upper()
        ox, oy = (x, y) if rel else (0.0, 0.0)
        if c == 'M':
            if pts:
                subs.append((pts, False))
            a = take(2)
            x, y = a[0] + ox, a[1] + oy
            sx, sy = x, y
            pts = [(x, y)]
            cmd = 'l' if rel else 'L'        # more pairs after a move are lines
            prev_ctrl = None
        elif c == 'L':
            a = take(2)
            x, y = a[0] + ox, a[1] + oy
            pts.append((x, y))
            prev_ctrl = None
        elif c == 'H':
            a = take(1)
            x = a[0] + ox
            pts.append((x, y))
            prev_ctrl = None
        elif c == 'V':
            a = take(1)
            y = a[0] + oy
            pts.append((x, y))
            prev_ctrl = None
        elif c in 'CS':
            if c == 'C':
                a = take(6)
                c1 = (a[0] + ox, a[1] + oy)
                c2, e = (a[2] + ox, a[3] + oy), (a[4] + ox, a[5] + oy)
            else:
                a = take(4)
                c1 = (2 * x - prev_ctrl[0], 2 * y - prev_ctrl[1]) if prev_ctrl and prev_cmd in 'CcSs' else (x, y)
                c2, e = (a[0] + ox, a[1] + oy), (a[2] + ox, a[3] + oy)
            if not pts:
                pts = [(x, y)]
            pts += _cubic((x, y), c1, c2, e, _steps((x, y), c1, c2, e))
            prev_ctrl = c2
            x, y = e
        elif c in 'QT':
            if c == 'Q':
                a = take(4)
                q, e = (a[0] + ox, a[1] + oy), (a[2] + ox, a[3] + oy)
            else:
                a = take(2)
                q = (2 * x - prev_ctrl[0], 2 * y - prev_ctrl[1]) if prev_ctrl and prev_cmd in 'QqTt' else (x, y)
                e = (a[0] + ox, a[1] + oy)
            c1 = (x + 2 / 3 * (q[0] - x), y + 2 / 3 * (q[1] - y))
            c2 = (e[0] + 2 / 3 * (q[0] - e[0]), e[1] + 2 / 3 * (q[1] - e[1]))
            if not pts:
                pts = [(x, y)]
            pts += _cubic((x, y), c1, c2, e, _steps((x, y), c1, c2, e))
            prev_ctrl = q
            x, y = e
        elif c == 'A':                        # not in the 34 font: drawn as a straight line to its end
            a = take(7)
            x, y = a[5] + ox, a[6] + oy
            pts.append((x, y))
            prev_ctrl = None
        else:
            i += 1
        prev_cmd = cmd
    if pts:
        subs.append((pts, False))
    return subs


def _ellipse(cx, cy, rx, ry, n=None):
    n = n or max(12, min(48, int((rx + ry) * 3)))
    return [(cx + rx * math.cos(2 * math.pi * k / n), cy + ry * math.sin(2 * math.pi * k / n)) for k in range(n)]


def _paint(el, inherited):
    """An element's fill and stroke, with what its groups set."""
    p = dict(inherited)
    for k in ('fill', 'stroke', 'stroke-width', 'display'):
        if el.get(k) is not None:
            p[k] = el.get(k)
    st = el.get('style')
    if st:
        for part in st.split(';'):
            if ':' in part:
                k, v = part.split(':', 1)
                if k.strip() in ('fill', 'stroke', 'stroke-width', 'display'):
                    p[k.strip()] = v.strip()
    return p


FRAME = '#FFFF00'           # the drawing's yellow boxes: a glyph's cell, not drawn


class Glyph:
    """One glyph: strokes [(points, closed)] and fills [(points, is_dot)] in the drawing's units, the yellow cells it
    holds, its box (x0, y0, x1, y1) and the top of its row."""

    def __init__(self, char):
        self.char = char
        self.strokes, self.fills, self.frames = [], [], []
        self.box = None

    def finish(self):
        xs, ys = [], []
        for pts, closed in self.strokes:
            xs += [p[0] for p in pts]
            ys += [p[1] for p in pts]
        for pts, outlined in self.fills:
            xs += [p[0] for p in pts]
            ys += [p[1] for p in pts]
        for x0, y0, x1, y1 in self.frames:
            xs += [x0, x1]
            ys += [y0, y1]
        self.box = (min(xs), min(ys), max(xs), max(ys)) if xs else (0.0, 0.0, 0.0, 0.0)
        # the row of the drawing the glyph stands in: its top, on the 5-unit grid the letters are drawn on
        self.top = round(self.box[1] / 5.0) * 5.0
        return self

    @property
    def width(self):
        return self.box[2] - self.box[0]


def decode_id(gid):
    """An Illustrator id to the one character it names, or None: _x26_ is '&', a suffix _1_ is dropped."""
    m = re.fullmatch(r'(?:_x([0-9A-Fa-f]{2})_|([^_]))(?:_\d+_)?', gid or '')
    if not m:
        return None
    return chr(int(m.group(1), 16)) if m.group(1) else m.group(2)


class Font:
    def __init__(self, svg=None, kern=None, icons=False, **calibration):
        self.svg_file = Path(svg) if svg else DISPLAY / 'op_font_34.svg'
        self.kern_file = Path(kern) if kern else DISPLAY / 'kerntable.json'
        self.icons = icons
        self.cal = dict(CALIBRATION)
        self.cal.update(calibration)
        self.glyphs = {}
        self.kerning = {}
        self._load()

    # ---- reading the font
    def _load(self):
        root = ET.parse(self.svg_file).getroot()
        for el in root.iter():
            ch = decode_id(el.get('id'))
            if ch is None or ch in self.glyphs:
                continue
            g = Glyph(ch)
            self._collect(el, g, {'fill': '#000000', 'stroke': 'none'})
            self.glyphs[ch] = g.finish()
        if self.kern_file.exists():
            table = json.loads(self.kern_file.read_text())
            table = table.get('kerntable', table)
            self.kerning = {k: float(v) for k, v in table.items() if len(k) == 2}

    def _collect(self, el, g, inherited):
        p = _paint(el, inherited)
        if p.get('display') == 'none':
            return
        tag = el.tag.split('}')[-1]
        stroke = p.get('stroke', 'none').upper()
        fill = p.get('fill', 'none').upper()
        geo = []                               # [(points, closed)]
        if tag == 'path':
            geo = parse_path(el.get('d', ''))
        elif tag in ('polyline', 'polygon'):
            v = _num_list(el.get('points', ''))
            geo = [(list(zip(v[0::2], v[1::2])), tag == 'polygon')]
        elif tag == 'line':
            geo = [([(float(el.get('x1', 0)), float(el.get('y1', 0))), (float(el.get('x2', 0)), float(el.get('y2', 0)))], False)]
        elif tag in ('circle', 'ellipse'):
            cx, cy = float(el.get('cx', 0)), float(el.get('cy', 0))
            rx = float(el.get('r', el.get('rx', 0)))
            ry = float(el.get('r', el.get('ry', 0)))
            geo = [(_ellipse(cx, cy, rx, ry), True)]
        elif tag == 'rect':
            x, y = float(el.get('x', 0)), float(el.get('y', 0))
            w, h = float(el.get('width', 0)), float(el.get('height', 0))
            if stroke == FRAME:
                g.frames.append((x, y, x + w, y + h))
                return
            geo = [([(x, y), (x + w, y), (x + w, y + h), (x, y + h)], True)]
        for child in el:
            self._collect(child, g, p)
        for pts, closed in geo:
            if len(pts) < 1:
                continue
            if fill not in ('NONE', ''):
                # a filled shape; a small one (a dot) the file outlines in a light grey: the unit draws it whole
                g.fills.append((pts, stroke not in ('NONE', '') and stroke != '#000000'))
            if stroke not in ('NONE', '') and (fill in ('NONE', '') or stroke == '#000000'):
                g.strokes.append((pts, closed))

    # ---- layout
    def glyph(self, ch):
        """A character's glyph, or None. A capital is its small letter, as op1f_text shows it: the drawing's own
        capitals are TE's icons (ICONS), drawn only by a Font made with icons=True."""
        if 'A' <= ch <= 'Z' and not (self.icons and ch in self.glyphs):
            ch = ch.lower()
        return self.glyphs.get(ch)

    def advance(self, g, scale=None):
        """A glyph's advance before kerning, in whole px. The unit draws each glyph into a picture of its own, from
        one whole pixel left of its box to the whole pixel its stroke reaches on the right, and sets the next one a
        pixel further: ceil(width + half the stroke) + 2."""
        c = self.cal
        s = scale if scale is not None else c['scale']
        w = g.width if g is not None else c['space']
        return int(math.ceil(w * s + c['reach'] * s / 2 - 1 / 64.0)) + c['margin']   # a hair over a pixel does not count

    def kern(self, a, b, scale=None):
        """The pair's kerning in whole px (the table's units at the size, rounded half away from zero)."""
        s = scale if scale is not None else self.cal['scale']
        v = self.kerning.get(a + b, 0.0) * s
        return int(math.floor(abs(v) + 0.5)) * (1 if v >= 0 else -1)

    def layout(self, text, scale=None):
        """[(glyph, pen)]: where each glyph's box begins, in whole px from the text's start, and the text's width in
        px, from the first glyph's left stroke's centre to the last one's right (the ink reaches half a stroke more
        each side). A capital is its small letter; a space is 10 units wide; a character the font lacks is a '?', as
        the firmware shows it."""
        s = scale if scale is not None else self.cal['scale']
        out, pen, prev, last = [], 0, None, None
        for ch in text:
            g = None if ch == ' ' else (self.glyph(ch) or self.glyph('?'))
            if prev is not None:
                pen += self.advance(last, s) + self.kern(prev, ch, s)
            if g is not None:
                out.append((g, pen))
            prev, last = ch, g
        if not out:
            return out, 0.0
        g, pen = out[-1]
        return out, pen + g.width * s

    def width(self, text, scale=None):
        return self.layout(text, scale)[1]

    def shapes(self, text, x, y, scale=None, zoom=1.0):
        """The text's strokes [(points, closed)] and fills [(points, is_dot)] in px, and its width. (x, y) is the
        top-left as the unit's placeholder has it, in the unit's px; zoom magnifies the result (2 for a 2x preview),
        the layout staying the unit's own whole pixels."""
        c = self.cal
        s = scale if scale is not None else c['scale']
        k = s / c['scale']                      # the offsets grow with the size
        items, w = self.layout(text, s)
        strokes, fills = [], []
        for g, pen in items:
            ox = x + c['dx'] * k + pen - g.box[0] * s
            oy = y + c['dy'] * k - g.top * s
            for pts, closed in g.strokes:
                strokes.append(([((ox + px * s) * zoom, (oy + py * s) * zoom) for px, py in pts], closed))
            for pts, dot in g.fills:
                fills.append(([((ox + px * s) * zoom, (oy + py * s) * zoom) for px, py in pts], dot))
        return strokes, fills, w * zoom

    def stroke_px(self, scale=None, zoom=1.0):
        s = scale if scale is not None else self.cal['scale']
        return self.cal['stroke'] * s * zoom

    def _dots(self, fills, scale, zoom):
        """Fills as polygons: a dot (the file's small grey-outlined circle) made round and grown as the unit draws it."""
        s = scale if scale is not None else self.cal['scale']
        out = []
        for pts, dot in fills:
            if dot:
                cx = sum(p[0] for p in pts) / len(pts)
                cy = sum(p[1] for p in pts) / len(pts)
                r = max(math.hypot(p[0] - cx, p[1] - cy) for p in pts) + self.cal['dot'] * s * zoom
                out.append((_ellipse(cx, cy, r, r, 16), True, (cx, cy, r)))
            else:
                out.append((pts, False, None))
        return out

    # ---- SVG
    def path_data(self, text, x, y, scale=None, zoom=1.0):
        """The text as SVG path data: (strokes, fills), each one path's d (M/L/Z, absolute). The strokes are to be drawn
        stroke_px() wide, square caps, miter joins; the fills filled (the dots, and the few filled glyphs)."""
        strokes, fills, w = self.shapes(text, x, y, scale, zoom)
        f = lambda v: ('%.2f' % v).rstrip('0').rstrip('.')
        sd = ''.join('M' + 'L'.join('%s,%s' % (f(px), f(py)) for px, py in pts) + ('Z' if closed else '') for pts, closed in strokes)
        fd = ''.join('M' + 'L'.join('%s,%s' % (f(px), f(py)) for px, py in pts) + 'Z' for pts, dot, circle in self._dots(fills, scale, zoom))
        return sd, fd

    def svg(self, text, x, y, colour, scale=None, zoom=1.0, stroke=None):
        """The text as SVG elements, stroked as the unit draws it. stroke: the strokes' width in px, if not the unit's."""
        sd, fd = self.path_data(text, x, y, scale, zoom)
        width = stroke if stroke is not None else self.stroke_px(scale, zoom)
        out = ''
        if sd:
            out += '<path fill="none" stroke="%s" stroke-width="%s" stroke-linecap="square" stroke-linejoin="%s" d="%s"/>' % (
                colour, ('%.2f' % width).rstrip('0').rstrip('.'), self.cal['join'], sd)
        if fd:
            out += '<path fill="%s" d="%s"/>' % (colour, fd)
        return out

    # ---- pixels (Pillow)
    def coverage(self, text, x, y, scale=None, zoom=1.0, ss=16, clip=None):
        """The text's coverage as an 'L' image (0-255, each pixel's share under the strokes, after the gamma) and the
        image's top-left (whole px). Drawn ss times finer and averaged down. clip: (x0, y0, x1, y1) to keep to."""
        from PIL import Image, ImageDraw
        c = self.cal
        s = scale if scale is not None else c['scale']
        strokes, fills, w = self.shapes(text, x, y, s, zoom)
        pts = [p for P, _ in strokes for p in P] + [p for P, _ in fills for p in P]
        if not pts:
            return None, (0, 0)
        m = (self.stroke_px(s) + c['dot'] * s) * zoom + 2
        rx0 = int(math.floor(min(p[0] for p in pts) - m))
        ry0 = int(math.floor(min(p[1] for p in pts) - m))
        rx1 = int(math.ceil(max(p[0] for p in pts) + m))
        ry1 = int(math.ceil(max(p[1] for p in pts) + m))
        if clip:
            rx0, ry0 = max(rx0, clip[0]), max(ry0, clip[1])
            rx1, ry1 = min(rx1, clip[2]), min(ry1, clip[3])
            if rx1 <= rx0 or ry1 <= ry0:
                return None, (0, 0)
        big = Image.new('L', ((rx1 - rx0) * ss, (ry1 - ry0) * ss), 0)
        dr = ImageDraw.Draw(big)
        # Pillow fills the subpixels whose centres a shape reaches, both edges kept: a shape is moved half a subpixel
        # up and left and drawn half a subpixel thinner, so the subpixels it fills are those it covers.
        half = self.stroke_px(s, zoom) / 2 * ss - 0.5
        S = lambda p: ((p[0] - rx0) * ss - 0.5, (p[1] - ry0) * ss - 0.5)
        for P0, closed in strokes:
            P = [S(p) for p in P0]
            if closed and P[0] != P[-1]:
                P.append(P[0])
            segs = list(zip(P, P[1:])) or [(P[0], P[0])]
            for j, (a, b) in enumerate(segs):
                dx, dy = b[0] - a[0], b[1] - a[1]
                L = math.hypot(dx, dy)
                ux, uy = (dx / L, dy / L) if L > 1e-9 else (1.0, 0.0)
                nx, ny = -uy * half, ux * half
                ea = half if (j == 0 and not closed) else 0.0           # square caps at an open path's ends
                eb = half if (j == len(segs) - 1 and not closed) else 0.0
                a2 = (a[0] - ux * ea, a[1] - uy * ea)
                b2 = (b[0] + ux * eb, b[1] + uy * eb)
                dr.polygon([(a2[0] + nx, a2[1] + ny), (b2[0] + nx, b2[1] + ny), (b2[0] - nx, b2[1] - ny), (a2[0] - nx, a2[1] - ny)], fill=255)
            joins = [(segs[j - 1], segs[j]) for j in range(1 if not closed else 0, len(segs))]
            for (a, q), (_, b) in joins:
                if c['join'] == 'round':
                    dr.ellipse([q[0] - half, q[1] - half, q[0] + half, q[1] + half], fill=255)
                else:
                    _miter(dr, a, q, b, half, 4.0)
        for P0, dot, circle in self._dots(fills, s, zoom):
            if dot:
                cx, cy = S(circle[:2])
                r = circle[2] * ss - 0.5
                dr.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
            else:
                dr.polygon([S(p) for p in P0], fill=255)
        small = big.reduce(ss)
        g = c['gamma']
        if g != 1.0:
            small = small.point([int(round(255 * (v / 255.0) ** g)) for v in range(256)])
        return small, (rx0, ry0)

    def draw(self, image, text, x, y, colour, scale=None, zoom=1.0, ss=None, rgb565=False):
        """Draw the text onto a Pillow image (RGB or RGBA), anti-aliased, its top-left at (x, y) in the unit's px (the
        image's px times zoom). rgb565: the pixels the text touches as the unit's screen shows them (see screen565())."""
        from PIL import Image
        ss = ss or max(4, int(16 / zoom))
        cov, (ox, oy) = self.coverage(text, x, y, scale, zoom, ss, clip=(0, 0) + image.size)
        if cov is None:
            return image
        box = (ox, oy, ox + cov.width, oy + cov.height)
        under = image.crop(box)
        layer = Image.new('RGBA', cov.size, _rgb(colour) + (0,))
        layer.putalpha(cov)
        if under.mode == 'RGBA':
            under.alpha_composite(layer)
        else:
            under = Image.alpha_composite(under.convert('RGBA'), layer).convert(under.mode)
        if rgb565:
            under.paste(screen565(under), (0, 0), cov.point(lambda v: 255 if v else 0))
        image.paste(under, box[:2])
        return image

    def overlay(self, text, colour, scale=None, zoom=1.0, pad=2, ss=None):
        """The text alone on a transparent image, its top-left (where a placeholder would be) at (pad, pad) unit px:
        a PNG overlay (save it with .save(path)) to lay at ((x - pad) * zoom, (y - pad) * zoom)."""
        from PIL import Image
        s = scale if scale is not None else self.cal['scale']
        k = s / self.cal['scale']
        w = self.width(text, s)
        h = UNITS_TALL * s + self.cal['dy'] * k + self.stroke_px(s) / 2 + 1
        size = (int(math.ceil((w + 2 * pad) * zoom)), int(math.ceil((h + 2 * pad) * zoom)))
        out = Image.new('RGBA', size, _rgb(colour) + (0,))
        cov, (ox, oy) = self.coverage(text, pad, pad, s, zoom, ss or max(4, int(16 / zoom)), clip=(0, 0) + size)
        if cov is not None:
            alpha = Image.new('L', size, 0)
            alpha.paste(cov, (ox, oy))
            out.putalpha(alpha)
        return out


def _miter(dr, a, q, b, half, limit):
    """The outer corner where the segment a-q turns into q-b: a miter, or a bevel past the limit."""
    d1 = (q[0] - a[0], q[1] - a[1])
    d2 = (b[0] - q[0], b[1] - q[1])
    l1, l2 = math.hypot(*d1), math.hypot(*d2)
    if l1 < 1e-9 or l2 < 1e-9:
        dr.ellipse([q[0] - half, q[1] - half, q[0] + half, q[1] + half], fill=255)
        return
    n1 = (-d1[1] / l1, d1[0] / l1)
    n2 = (-d2[1] / l2, d2[0] / l2)
    sg = -1.0 if (n1[0] * d2[0] + n1[1] * d2[1]) > 0 else 1.0      # the outer side
    A = (q[0] + sg * n1[0] * half, q[1] + sg * n1[1] * half)
    B = (q[0] + sg * n2[0] * half, q[1] + sg * n2[1] * half)
    dot = n1[0] * n2[0] + n1[1] * n2[1]
    if 1 + dot > 1e-9 and 1 / math.sqrt((1 + dot) / 2) <= limit:
        m = ((n1[0] + n2[0]) / (1 + dot), (n1[1] + n2[1]) / (1 + dot))
        tip = (q[0] + sg * m[0] * half, q[1] + sg * m[1] * half)
        dr.polygon([q, A, tip, B], fill=255)
    else:
        dr.polygon([q, A, B], fill=255)


def screen565(image):
    """An image as the unit's screen shows it: each channel cut to 5, 6 and 5 bits (the low bits dropped), read
    back as the unit's screenshots have it, v * 255 // 31 (63 for green)."""
    lut = [((v >> 3) * 255) // 31 for v in range(256)] + [((v >> 2) * 255) // 63 for v in range(256)] + \
          [((v >> 3) * 255) // 31 for v in range(256)]
    if image.mode == 'RGBA':
        return image.convert('RGB').point(lut).convert('RGBA')
    return image.convert('RGB').point(lut)


def _rgb(colour):
    c = colour.lstrip('#')
    if len(c) == 3:
        c = ''.join(ch * 2 for ch in c)
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))


_FONT = None


def font(**calibration):
    """The unit's font, read once (a Font of its own when a calibration is given)."""
    global _FONT
    if calibration:
        return Font(**calibration)
    if _FONT is None:
        _FONT = Font()
    return _FONT


def available():
    return (DISPLAY / 'op_font_34.svg').exists()


# The unit's screenshots the calibration was measured on, and the texts op1f_text set in them: (text, placeholder x,
# y, colour, the window compared). Meter's 'odd' is where meter.cpp's dress() moves it (x 172 + 36).
CHECKS = {
    '2026-11-23_22-34-52.png': [('meter', 24, 2, '#5A6573', (18, 0, 110, 21)), ('tape', 201, 2, '#8B6539', (198, 0, 262, 21)),
                                ('bar', 306, 2, '#A2A4A6', (300, 0, 352, 21)), ('bar . beat', 24, 135, '#5A6573', (18, 132, 158, 154)),
                                ('2.2', 46, 171, '#A2A4A6', (40, 168, 90, 190)), ('odd', 208, 182, '#CDD0C2', (196, 178, 262, 200)),
                                ('7', 322, 139, '#A2A4A6', (316, 136, 340, 157)), ('beats', 384, 139, '#5A6573', (378, 136, 456, 157)),
                                ('4', 322, 183, '#A2A4A6', (316, 180, 340, 202)), ('note', 384, 183, '#5A6573', (378, 180, 456, 202))],
    '2026-11-23_22-17-32.png': [(n, 32 + 116 * k, 156 + 28 * r, '#CDD0C2' if r == 0 else '#A2A4A6', (28 + 116 * k, 154 + 28 * r, 108 + 116 * k, 174 + 28 * r))
                                for r, row in enumerate([['cut', 'res', 'env', 'decay'], ['wave', 'drift', 'air', 'sus']]) for k, n in enumerate(row)],
}


def check(f=None, shots=None):
    """The error of each text against the unit's screenshots: {shot: [(text, mean |difference| per channel 0-255)]},
    the text drawn on black as the screen shows it (rgb565), compared inside its window."""
    from PIL import Image
    f = f or font()
    shots = Path(shots) if shots else DISPLAY.parent / 'shots'
    out = {}
    for name, items in CHECKS.items():
        if not (shots / name).exists():
            continue
        shot = Image.open(shots / name).convert('RGB')
        mine = Image.new('RGB', shot.size)
        for text, x, y, colour, win in items:
            f.draw(mine, text, x, y, colour, rgb565=True)
        out[name] = []
        for text, x, y, colour, win in items:
            a, b = shot.crop(win).tobytes(), mine.crop(win).tobytes()
            out[name].append((text, sum(abs(p - q) for p, q in zip(a, b)) / len(a)))
    return out


if __name__ == '__main__':
    if sys.argv[1:2] == ['check']:
        for name, rows in check().items():
            total = sum(e for t, e in rows) / len(rows)
            print('%s: %s; all %.2f' % (name, ', '.join('%s %.2f' % r for r in rows), total))
        sys.exit(0)
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    f = font()
    colour = sys.argv[3] if len(sys.argv) > 3 else '#CDD0C2'
    zoom = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
    f.overlay(sys.argv[1], colour, zoom=zoom).save(sys.argv[2])
    print('%s: %.2f px wide at the unit\'s size' % (sys.argv[2], f.width(sys.argv[1])))
