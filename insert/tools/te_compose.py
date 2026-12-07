#!/usr/bin/env python3
"""te_compose: pages of our packs put together on the unit from its own pictures (open-field's picture instructions of
the second kind, docs/base.md "Level 1: pictures"). Shared by the author's pages' makers; here, vtape_face.py.

The toolkit (first written for the author's guitar pack): a stock picture read as a tree of spans (`Pic`, parts
found by their ids or places), a set of instructions in the making (`Page`: `part` copies one of TE's parts with its
ids left out, moved and scaled with `at`; `tag` recolours one; `holder` is a text's place for op1f_text; `a` adds bytes
of ours), and our own small shapes. The stock pictures are read at make time from a copy of the unit's own
content/display (the folder named, or UNIT_DISPLAY); nothing of them is written anywhere but a made picture, which belongs
outside every repository. Also: TE's letters measured (`te_width`, tefont.py), a layout check (every word on
the screen, wholly under markers' notice box or clear of it, clear of the other words and of solid parts) and the
made picture parsed (`made_picture`).
"""
import math, os, re, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent                     # insert/tools/ of this repository
OPEN_FIELD = Path(os.environ.get('OPEN_FIELD') or HERE.parents[2])
sys.path.insert(0, str(OPEN_FIELD / 'tools'))
sys.path.insert(0, str(OPEN_FIELD / 'scripts'))

MARKERS = (296, 0, 471, 31)                                # markers' notice box, drawn over the top right by another pack
SCREEN = (1, 0, 479, 216)                                  # what the screen shows of a picture


def f1(v):
    s = ('%.1f' % v).rstrip('0').rstrip('.')
    return '0' if s == '-0' else s


def pt(x, y):
    return '%s,%s' % (f1(x), f1(y))


TAG = re.compile(r'<(/?)([A-Za-z_][\w:.-]*)((?:\s+[^\s=>/]+\s*=\s*"[^"]*")*)\s*(/?)>', re.S)


class Node:
    def __init__(self, tag, attrs, start, open_end, parent):
        self.tag, self.attrs, self.start, self.open_end, self.parent = tag, attrs, start, open_end, parent
        self.end, self.children = None, []

    @property
    def id(self):
        return self.attrs.get('id')


class Pic:
    def __init__(self, text):
        self.text = text
        self.root, stack = None, []
        for m in TAG.finditer(text):
            close, tag, attrs, selfclose = m.group(1), m.group(2), m.group(3), m.group(4)
            if close:
                n = stack.pop()
                n.end = m.end()
                continue
            n = Node(tag, dict(re.findall(r'([\w:.-]+)\s*=\s*"([^"]*)"', attrs)), m.start(), m.end(), stack[-1] if stack else None)
            if stack:
                stack[-1].children.append(n)
            else:
                self.root = n
            if selfclose:
                n.end = m.end()
            else:
                stack.append(n)

    def walk(self, n=None):
        n = n or self.root
        yield n
        for c in n.children:
            yield from self.walk(c)

    def find(self, gid):
        """The element whose id is gid, or gid with the drawing tool's suffix (_1_, _000..._)."""
        pat = re.compile(r'%s(?:_\d+_|_0{4,}\d+_)?$' % re.escape(gid))
        for n in self.walk():
            if n.id and pat.match(n.id):
                return n
        raise KeyError('no element %s' % gid)


GEOMETRY = re.compile(r'(?<![\w-])(x|y|x1|y1|x2|y2|cx|cy|r|rx|ry|width|height|d|points|transform)="')
DROP = ('id', 'display')                                   # the unit's ids, and the display the code takes over


class Page:
    """A set of instructions in the making: ('a', text), ('c', s, offset, length), ('m', s, offset, length, scale, dx, dy);
    next stretches of one picture with only white space between joined (an `m` with the same move)."""

    def __init__(self, stock, names):
        self.stock = stock                                   # the stock pictures' texts, in the order of `names`
        self.names = names                                   # [(file name, bytes, CRC-32)]: the `from` lines
        self.pieces = []
        self.texts = []                                      # (gid, x, y, height, colour, align, words for the checks)
        self.solids = []                                     # boxes no word may cross: (name, box, page)
        self.page = 1

    def a(self, text):
        if not text:
            return
        if self.pieces and self.pieces[-1][0] == 'a':
            self.pieces[-1] = ('a', self.pieces[-1][1] + text)
        else:
            self.pieces.append(('a', text))

    def _join(self, kind, s, first, end, at):
        last = self.pieces[-1] if self.pieces else None
        if last and last[0] == kind and last[1] == s and (kind == 'c' or last[4:] == at) and last[2] + last[3] <= first \
                and not self.stock[s][last[2] + last[3]:first].strip():
            self.pieces[-1] = (kind, s, last[2], end - last[2]) + (() if kind == 'c' else last[4:])
            return True
        return False

    def stretch(self, s, first, end, at=None):
        if end <= first:
            return
        if at and GEOMETRY.search(self.stock[s][first:end]):
            if not self._join('m', s, first, end, at):
                self.pieces.append(('m', s, first, end - first) + tuple(at))
        elif not self._join('c', s, first, end, None):
            self.pieces.append(('c', s, first, end - first))

    def tag(self, s, a, b, at=None, colours=None, values=None):
        """One tag of picture s (a shape, or a group's opening tag): its id and display left out, its colours
        {attribute: hex} and other values {attribute: value} ours; with `at` (scale, dx, dy) in thousandths its
        geometry moved."""
        text = self.stock[s]
        tag = text[a:b]
        cuts = []
        for name in DROP:
            m = re.search(r'\s%s="[^"]*"' % name, tag)
            if m:
                cuts.append((a + m.start(), a + m.end(), ''))
        for name, hexv in (colours or {}).items():
            m = re.search(r'(?<![\w-])%s="#([0-9A-Fa-f]{6})"' % name, tag)
            if m:
                cuts.append((a + m.start(1), a + m.end(1), hexv.lstrip('#')))
        for name, value in (values or {}).items():
            m = re.search(r'(?<![\w-])%s="([^"]*)"' % name, tag)
            if m:
                cuts.append((a + m.start(1), a + m.end(1), value))
        here = a
        for first, end, put in sorted(cuts) + [(b, b, '')]:
            piece = text[here:first]
            if at and GEOMETRY.search(piece) and '<' not in piece and '>' not in piece:
                # the unit maps a moved stretch's geometry only in a tag's first or last piece (tools/picture_map.py):
                # geometry between two cuts would stay where it was, silently
                raise SystemExit('te_compose: a moved tag is cut in its middle, where its geometry is: %s' % tag[:80])
            self.stretch(s, here, first, at if at and GEOMETRY.search(piece) else None)
            self.a(put)
            here = end

    def part(self, s, node, at=None, colours=None):
        """An element of picture s with all inside it, the unit's ids and displays left out, moved with `at`."""
        text = self.stock[s]
        span = text[node.start:node.end]
        if not colours and not re.search(r'\s(?:%s)="' % '|'.join(DROP), span):
            self.stretch(s, node.start, node.end, at)
            return
        if not node.children:
            self.tag(s, node.start, node.end, at, colours)
            return
        self.tag(s, node.start, node.open_end, at, colours)
        for c in node.children:
            self.part(s, c, at, colours)
        close = text.rindex('</', node.start, node.end)
        self.stretch(s, close, node.end)

    def inner(self, s, node, at=None):
        """What an element holds, without its own tags."""
        for c in node.children:
            self.part(s, c, at)

    def group(self, gid, body=''):
        self.a('<g id="%s">%s' % (gid, body))

    def end(self):
        self.a('</g>')

    def holder(self, gid, x, y, colour, h=15, align='left', words=(), sw=None):
        """A text's place: a group holding one upright stroke, its top-left at (x, y), `h` px tall (the letters' size:
        the firmware's label maker takes the placeholder's height), in the letters' colour."""
        sw = sw or ('2' if h > 20 else '1.3')
        self.a('<g id="%s"><path fill="none" stroke="%s" stroke-width="%s" stroke-linecap="square" d="M%s,%sV%s"/></g>'
               % (gid, colour, sw, f1(x), f1(y + h), f1(y)))
        self.texts.append((gid, x, y, h, colour, align, tuple(words), self.page))

    def solid(self, name, box):
        self.solids.append((name, box, self.page))

    def instructions(self):
        import picture_map
        made, lines = 0, []
        for p in self.pieces:
            if p[0] == 'a':
                b = p[1].encode()
                made += len(b)
                lines.append(b'a %d\n' % len(b) + b + b'\n')
            elif p[0] == 'c':
                made += p[3]
                lines.append(b'c %d %d %d\n' % p[1:])
            else:
                s, off, n, scale, dx, dy = p[1:]
                made += len(picture_map.map_range(self.stock[s][off:off + n].encode('latin-1'), scale, dx, dy))
                lines.append(b'm %d %d %d %d %d %d\n' % p[1:])
        head = b'op1f picture 2\nsize %d\n' % made + b''.join(b'from %s %d %s\n' % (n.encode(), size, crc.encode()) for n, size, crc in self.names)
        return head + b''.join(lines)


def at_move(scale, sx, sy, x, y):
    """(scale, dx, dy) in thousandths that puts the point (sx, sy) of the unit's picture at (x, y)."""
    return (int(round(scale * 1000)), int(round((x - scale * sx) * 1000)), int(round((y - scale * sy) * 1000)))


def tenths(v):
    return int(round(v * 10))


def num(t):
    """A number of tenths as the unit's pictures write it (0.5, never .5)."""
    s = '%d' % (abs(t) // 10) + ('.%d' % (abs(t) % 10) if abs(t) % 10 else '')
    return ('-' + s) if t < 0 else s


def joined(ts):
    out = ''
    for i, t in enumerate(ts):
        n = num(t)
        out += n if (i == 0 or n.startswith('-')) else ',' + n
    return out


def compact(d):
    """Path data written short: the first move absolute, the rest relative, in tenths of a pixel, a minus sign as
    the separator where it can be (as the unit's pictures write theirs). Takes M L H V C Z, absolute."""
    toks = re.findall(r'[MLHVCZ]|-?\d*\.?\d+', d)
    out, i, cmd = '', 0, None
    x = y = sx = sy = 0
    first = True
    while i < len(toks):
        if toks[i] in 'MLHVCZ':
            cmd = toks[i]
            i += 1
            if cmd == 'Z':
                out += 'z'
                x, y = sx, sy
                continue
        k = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'C': 6}[cmd]
        v = [tenths(float(t)) for t in toks[i:i + k]]
        i += k
        if cmd == 'M':
            if first:
                out += 'M' + joined(v)
                first = False
            else:
                out += 'm' + joined([v[0] - x, v[1] - y])
            x, y = v
            sx, sy = x, y
            cmd = 'L'
        elif cmd == 'L':
            out += 'l' + joined([v[0] - x, v[1] - y])
            x, y = v
        elif cmd == 'H':
            out += 'h' + joined([v[0] - x])
            x = v[0]
        elif cmd == 'V':
            out += 'v' + joined([v[0] - y])
            y = v[0]
        else:
            out += 'c' + joined([v[0] - x, v[1] - y, v[2] - x, v[3] - y, v[4] - x, v[5] - y])
            x, y = v[4], v[5]
    return out


def path(d, c, w=1.3, cap=None, fill=None):
    """A path of ours: open ones unfilled, a cap only where asked (the default butt otherwise)."""
    capa = ' stroke-linecap="%s"' % cap if cap else ''
    return '<path fill="%s" stroke="%s" stroke-width="%s"%s d="%s"/>' % (fill or 'none', c, f1(w), capa, compact(d))


def circle(cx, cy, r, c=None, w=1.3, fill=None):
    if fill and not c:
        return '<circle fill="%s" cx="%s" cy="%s" r="%s"/>' % (fill, f1(cx), f1(cy), f1(r))
    return '<circle fill="%s" stroke="%s" stroke-width="%s" cx="%s" cy="%s" r="%s"/>' % (fill or 'none', c, f1(w), f1(cx), f1(cy), f1(r))


def line(x1, y1, x2, y2, c, w=1.3, cap=None):
    """A line of ours; a cap only where asked (the unit's pictures know round and square, and butt as the default)."""
    capa = ' stroke-linecap="%s"' % cap if cap else ''
    return '<line fill="none" stroke="%s" stroke-width="%s"%s x1="%s" y1="%s" x2="%s" y2="%s"/>' % (
        c, f1(w), capa, f1(x1), f1(y1), f1(x2), f1(y2))


def rect(x, y, w, h, c, sw=1.3):
    return '<rect fill="none" stroke="%s" stroke-width="%s" x="%s" y="%s" width="%s" height="%s"/>' % (c, f1(sw), f1(x), f1(y), f1(w), f1(h))


def rounded(x0, y0, x1, y1, r):
    """A rounded rectangle as M/H/V/C (the unit's pictures write theirs so: no arcs)."""
    k = r * 0.4477
    return ('M%sH%sC%s %s %sV%sC%s %s %sH%sC%s %s %sV%sC%s %s %sZ'
            % (pt(x0 + r, y0), f1(x1 - r), pt(x1 - r + k, y0), pt(x1, y0 + r - k), pt(x1, y0 + r), f1(y1 - r),
               pt(x1, y1 - r + k), pt(x1 - r + k, y1), pt(x1 - r, y1), f1(x0 + r), pt(x0 + r - k, y1), pt(x0, y1 - r + k),
               pt(x0, y1 - r), f1(y0 + r), pt(x0, y0 + r - k), pt(x0 + r - k, y0), pt(x0 + r, y0)))


def arc_d(cx, cy, r, a0, a1):
    """An arc as cubic pieces (degrees, 0 = right, clockwise on the screen), no SVG arc command."""
    n = max(1, int(abs(a1 - a0) / 45 + 0.999))
    d = ''
    for i in range(n):
        t0 = math.radians(a0 + (a1 - a0) * i / n)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / n)
        k = 4 / 3 * math.tan((t1 - t0) / 4) * r
        p0 = (cx + r * math.cos(t0), cy + r * math.sin(t0))
        p3 = (cx + r * math.cos(t1), cy + r * math.sin(t1))
        c1 = (p0[0] - k * math.sin(t0), p0[1] + k * math.cos(t0))
        c2 = (p3[0] + k * math.sin(t1), p3[1] - k * math.cos(t1))
        if i == 0:
            d += 'M' + pt(*p0)
        d += 'C%s %s %s' % (pt(*c1), pt(*c2), pt(*p3))
    return d


# ---------------------------------------------------------------- the unit's pictures, read at make time

def find_display(first_name, arg=None):
    for c in ([arg] if arg else []) + ([os.environ['UNIT_DISPLAY']] if os.environ.get('UNIT_DISPLAY') else []) + \
            [str(p / 'unit' / 'display') for p in Path(__file__).resolve().parents]:
        if c and Path(c, first_name).is_file():
            return Path(c)
    return None


def read_stock(display, names):
    out = []
    for name, size, crc in names:
        data = Path(display, name).read_bytes()
        got = '%08x' % (zlib.crc32(data) & 0xffffffff)
        if len(data) != size or got != crc:
            sys.exit('%s is not OS 1.7.3\'s own (%d bytes, CRC-32 %s; the page is made for %d, %s)' % (name, len(data), got, size, crc))
        out.append(data.decode('latin-1'))
    return out


def made_picture(instructions, display, who):
    """The picture the unit makes from the instructions, parsed (a broken picture can hang the unit)."""
    import picture_make
    import xml.etree.ElementTree as ET
    made = picture_make.make(instructions, picture_make.stock_reader(str(display)), most=8)
    try:
        ET.fromstring(made)
    except ET.ParseError as e:
        sys.exit('%s: the picture made does not parse (%s): nothing written' % (who, e))
    return made


# ---------------------------------------------------------------- TE's letters, measured

def te_width(words, h=15):
    import tefont
    if not hasattr(te_width, 'fonts'):
        te_width.fonts = {}
    if h not in te_width.fonts:
        te_width.fonts[h] = tefont.font() if h == 15 else tefont.Font(stroke=(2.0 if h > 20 else 1.3) / (h / 20.0))
    return te_width.fonts[h].width(words, h / 20.0)


def text_box(x, top, h, words, align='left'):
    """The box TE's letters take on the screen for a placeholder at (x, top) of height h."""
    w = te_width(words, h)
    if align == 'centre':
        x = x - w / 2
    elif align == 'right':
        x = x - w
    s = h / 20.0
    sw = 1.5 * h / 15.0
    return (x - sw / 2, top + s / 0.75 - sw / 2, x + w + sw / 2, top + s / 0.75 + 20 * s + sw / 2)


def inter(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def inside(a, b):
    return a[0] >= b[0] and a[2] <= b[2] and a[1] >= b[1] and a[3] <= b[3]


def grow(b, g):
    return (b[0] - g, b[1] - g, b[2] + g, b[3] + g)


def check_words(places, solids=(), gap=0):
    """places: {place: [(words, box), ...]} every text each place can show; solids: [(name, box)]. The faults.
    gap: the clear pixels kept between two texts, a text and a solid, and a text and the screen's edge."""
    places = {k: [(w, grow(b, gap / 2.0)) for w, b in v] for k, v in places.items()}
    solids = [(n, grow(b, gap / 2.0)) for n, b in solids]
    bad = []
    widest = {}
    for key, items in places.items():
        for words, b in items:
            e = grow(b, gap / 2.0)
            if e[0] < SCREEN[0] or e[1] < SCREEN[1] or e[2] > SCREEN[2] or e[3] > SCREEN[3]:
                bad.append('%s: %r off the screen %s' % (key, words, tuple(round(v, 1) for v in b)))
            if inter(b, MARKERS) and not inside(b, MARKERS):
                bad.append('%s: %r partly under markers\' box %s' % (key, words, tuple(round(v, 1) for v in b)))
            for sname, sb in solids:
                if inter(b, sb):
                    bad.append('%s: %r crosses %s' % (key, words, sname))
            if key not in widest or (b[2] - b[0]) * (b[3] - b[1]) > (widest[key][2] - widest[key][0]) * (widest[key][3] - widest[key][1]):
                widest[key] = b
    keys = list(widest)
    for i, a in enumerate(keys):
        for k in keys[i + 1:]:
            for wa, ba in places[a]:
                if any(inter(ba, bb) for wb, bb in places[k]):
                    bad.append('%s and %s overlap' % (a, k))
                    break
    return sorted(set(bad))


def q10(v):
    return int(round(v * 1024))
