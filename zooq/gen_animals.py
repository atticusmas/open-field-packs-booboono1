#!/usr/bin/env python3
"""Write eq_animals.h: the cover masks of the page's animals. Run it again after changing a number or a drawing here.

  python3.12 -I gen_animals.py

The animals are our own stroke drawings, in the style of the design boards (a black body with an outline of ANIMAL_STROKE
pixels in the page's ink, a few strokes in the band's colour). They are never traced from any device picture or firmware
graphic, and the boards' files are not copied: the shapes below are written out here as points, lines, curves and circles.
Each pose is rasterised here into blocks of cover bytes (0 none to 255 all of the colour) that the pack paints with the
base's op1f_paint_mask, so the unit does no drawing arithmetic of its own, and the Mac tests paint the very same bytes.

  ANIMAL_STROKE   the weight of the outlines in device pixels (the boards' stroke width times their scale is about 1.5).
  COVER_FLOOR     a cover below this is dropped to 0.
  GROUND_ROW      the row the ground animals' feet stand on: the lowest ink row of a ground animal's rest pose. The
                  dashes of the ground line are on the row under it (160), so no ink of a ground animal reaches it.
  FLY_Y           the row of the fliers' anchor (the bird's height on board O).
  WHALE_LIFT      the pixels the whale stands above the line: 0 puts it on the line as the decision D-04 says; board O
                  floats it about 34 pixels. The owner chooses on the preview.
  SPOT_X          the x of the anchor of each band's animal (blue, ochre, grey, red).
  SUPERSAMPLE     the sub-points a pixel is cut into each way when a filled shape's coverage is worked out.
  ANIMAL_COVER_LIMIT  the most cover bytes all fourteen animals may take: the generator refuses a total above it, and a
                  projection for the whole roster above it from the animals drawn so far.
  COVER_BITS      8: one cover byte a pixel. 4: the cover at 16 levels, two pixels a byte (the first in the high half),
                  which eq_page.h unpacks into a buffer before it paints each sprite. It stays 8 unless the projection is
                  refused; the limit is never raised silently.

Two layers a pose: the ink (painted in the page's ink) and the accent (in the band's colour), and a third, the shadow, in the
ground line's grey. A black fill knocks out whatever is under it in the ink and the accent; a stroke adds to its own layer and
takes from the other, so the two never mix in one pixel.

Every sprite is kept as a block of w x h cover bytes, row by row from the top, with its top left dx, dy from the animal's
anchor (x SPOT_X, y EQ_ANIMAL_FOOT_Y). A pose is up to three sprites (ink, accent, shadow) and a vertical offset dy.
"""
import math
import os

ANIMAL_STROKE = 1.5
assert 0.8 <= ANIMAL_STROKE <= 2.5
COVER_FLOOR = 8
assert 1 <= COVER_FLOOR <= 32
GROUND_ROW = 159
assert 100 <= GROUND_ROW <= 159
FLY_Y = 108
assert 60 <= FLY_Y <= 140
WHALE_LIFT = 0
assert 0 <= WHALE_LIFT <= 60
SPOT_X = (172, 228, 282, 334)
assert len(SPOT_X) == 4
SUPERSAMPLE = 4
assert 1 <= SUPERSAMPLE <= 8
ANIMAL_COVER_LIMIT = 160000
assert 1 <= ANIMAL_COVER_LIMIT <= 200000
COVER_BITS = 4               # 4 since the four main animals and their BIG poses: at 8 the projection for 14 was 180,863 (limit 160,000)
assert COVER_BITS in (8, 4)

# The fourteen animals in the order of the ids of the header (D-01), each with its band.
ANIMALS = ['whale', 'elephant', 'rhino', 'tiger', 'zebra', 'lion', 'bear', 'rabbit', 'hedgehog', 'cat', 'squirrel',
           'bird', 'bat', 'butterfly']
BAND_OF = [0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3]
FLIERS = ('bird', 'bat', 'butterfly')
# The animals whose kind has a gain (the low shelf, the bell and the high shelf of D-01): only these have a BIG pose (D-15), the
# animal drawn again at BIG_SCALE times its scale while its gain shows. The eight others have none.
GAIN_ANIMALS = ('whale', 'tiger', 'bear', 'rabbit', 'squirrel', 'bird')
BIG_SCALE = 1.25
BIG = 12
# The bigger animal grows about its anchor and is then moved sideways by this many pixels, so that two neighbours drawn bigger at
# once never touch: the whale's tail fin and the tiger's head are a pixel apart at rest and would meet at 1.25 times.
BIG_DX = {'whale': -2, 'tiger': 2, 'squirrel': -3}
assert len(ANIMALS) == 14 and len(BAND_OF) == 14 and all(a in ANIMALS for a in GAIN_ANIMALS)
# The poses: 0 rest; 1 to 9 the loop (build, peak, settle, each at strength 1 to 3); 10 squash and 11 overshoot (the pop of
# a new animal); 12 the animal drawn bigger while its gain shows.
POSE_NAMES = ['rest', 'build1', 'build2', 'build3', 'peak1', 'peak2', 'peak3', 'settle1', 'settle2', 'settle3', 'squash',
              'overshoot', 'big']
POSES = len(POSE_NAMES)
LAYERS = ('ink', 'accent', 'shadow')
NONE = 0xffff


# ---------------------------------------------------------------- the rasteriser

def cover_of(distance, weight):
    c = max(0.0, min(1.0, weight / 2.0 + 0.5 - distance))
    return int(c * 255 + 0.5)


def seg_distance(px, py, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    l2 = dx * dx + dy * dy
    t = 0.0 if l2 == 0 else max(0.0, min(1.0, ((px - a[0]) * dx + (py - a[1]) * dy) / l2))
    return math.hypot(px - (a[0] + t * dx), py - (a[1] + t * dy))


def arc(L, R, T, B, a0, a1, step=5.0):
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


def mat_mul(m, n):
    return (m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1], m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
            m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5])


def mat_of(op):
    """One SVG-style operation as an affine matrix (a, b, c, d, e, f): x' = a x + c y + e, y' = b x + d y + f."""
    kind = op[0]
    if kind == 'translate':
        return (1, 0, 0, 1, op[1], op[2])
    if kind == 'scale':
        return (op[1], 0, 0, op[2] if len(op) > 2 else op[1], 0, 0)
    if kind == 'mirror':                                 # in x, about x = 0
        return (-1, 0, 0, 1, 0, 0)
    if kind == 'rotate':                                 # degrees, clockwise on the screen, about (cx, cy)
        a = math.radians(op[1])
        cx, cy = (op[2], op[3]) if len(op) > 3 else (0.0, 0.0)
        ca, sa = math.cos(a), math.sin(a)
        return (ca, sa, -sa, ca, cx - ca * cx + sa * cy, cy - sa * cx - ca * cy)
    raise KeyError(kind)


class Pose:
    """The shapes of one pose, in the board's design units; `scale` is the group's scale to device pixels. A shape is a
    list of subpaths (points, closed); a single point is a dot. Curves are flattened to segments of at most half a pixel
    after the scale. A shape has a fill (none, black or accent) and a stroke (none, ink, accent or shadow) and an opacity;
    push() opens a group with its own transform, in the order SVG gives them, and its opacity."""

    def __init__(self, scale):
        self.s = scale
        self.shapes = []                 # (subpaths, fill, stroke, opacity) in paint order
        self.m = (1, 0, 0, 1, 0, 0)
        self.opacity = 1.0
        self.stack = []

    def push(self, ops=(), opacity=1.0):
        self.stack.append((self.m, self.opacity))
        for op in ops:
            self.m = mat_mul(self.m, mat_of(op))
        self.opacity *= opacity

    def pop(self):
        self.m, self.opacity = self.stack.pop()

    def _add(self, subs, stroke, fill, opacity):
        m = self.m
        moved = [([(m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]) for x, y in pts], closed) for pts, closed in subs]
        self.shapes.append((moved, fill, stroke, self.opacity * opacity))

    def path(self, d, stroke='ink', fill=None, opacity=1.0):
        """An SVG-style path of M L H V C Q Z (and the same in lower case for relative moves), in design units."""
        import re
        tokens = re.findall(r'[MmLlHhVvCcQqZz]|-?\d*\.?\d+', d)
        subs, cur = [], []
        x = y = 0.0
        i = 0
        cmd = None

        def num():
            nonlocal i
            v = float(tokens[i])
            i += 1
            return v

        def seg_count(*pts):
            length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
            return max(2, int(math.ceil(length * self.s / 0.5)))

        while i < len(tokens):
            if tokens[i].isalpha():
                cmd = tokens[i]
                i += 1
                if cmd in 'Zz':
                    if cur:
                        subs.append((cur, True))
                    cur = []
                    continue
            rel = cmd.islower()
            c = cmd.upper()
            if c == 'M':
                if cur:
                    subs.append((cur, False))
                nx, ny = num(), num()
                x, y = (x + nx, y + ny) if rel else (nx, ny)
                cur = [(x, y)]
                cmd = 'l' if rel else 'L'
            elif c == 'L':
                nx, ny = num(), num()
                x, y = (x + nx, y + ny) if rel else (nx, ny)
                cur.append((x, y))
            elif c == 'H':
                nx = num()
                x = x + nx if rel else nx
                cur.append((x, y))
            elif c == 'V':
                ny = num()
                y = y + ny if rel else ny
                cur.append((x, y))
            elif c == 'Q':
                c1, e = (num(), num()), (num(), num())
                p0 = (x, y)
                if rel:
                    c1, e = (x + c1[0], y + c1[1]), (x + e[0], y + e[1])
                n = seg_count(p0, c1, e)
                for k in range(1, n + 1):
                    t = k / float(n)
                    cur.append(((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * c1[0] + t * t * e[0],
                                (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * c1[1] + t * t * e[1]))
                x, y = e
            elif c == 'C':
                c1, c2, e = (num(), num()), (num(), num()), (num(), num())
                p0 = (x, y)
                if rel:
                    c1, c2, e = (x + c1[0], y + c1[1]), (x + c2[0], y + c2[1]), (x + e[0], y + e[1])
                n = seg_count(p0, c1, c2, e)
                for k in range(1, n + 1):
                    t = k / float(n)
                    cur.append(((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * c1[0] + 3 * (1 - t) * t * t * c2[0] + t ** 3 * e[0],
                                (1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * c1[1] + 3 * (1 - t) * t * t * c2[1] + t ** 3 * e[1]))
                x, y = e
            else:
                raise KeyError(cmd)
        if cur:
            subs.append((cur, False))
        self._add(subs, stroke, fill, opacity)

    def ellipse(self, cx, cy, rx, ry, rot=0.0, stroke='ink', fill=None, opacity=1.0):
        pts = arc(cx - rx, cx + rx, cy - ry, cy + ry, 0, 360)[:-1]
        if rot:
            a = math.radians(rot)
            ca, sa = math.cos(a), math.sin(a)
            pts = [(cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca) for x, y in pts]
        self._add([(pts, True)], stroke, fill, opacity)

    def circle(self, cx, cy, r, stroke='ink', fill=None, opacity=1.0):
        self.ellipse(cx, cy, r, r, 0.0, stroke, fill, opacity)

    def dot(self, x, y, stroke='ink', opacity=1.0):
        self._add([([(x, y)], False)], stroke, None, opacity)

    def shape(self, pts, closed=True, stroke='ink', fill=None, opacity=1.0):
        """A shape of points the caller worked out (a trunk's outline, a mane): the points in design units, closed or not."""
        self._add([(list(pts), closed)], stroke, fill, opacity)

    def device(self):
        """The shapes in device pixels from the anchor: [(subpaths, fill, stroke, opacity)]."""
        out = []
        for subs, fill, stroke, opacity in self.shapes:
            out.append(([([(px * self.s, py * self.s) for px, py in pts], closed) for pts, closed in subs], fill, stroke, opacity))
        return out


def stroke_cover(subs):
    """{(i, j): cover 0 to 255} of the strokes of the subpaths: the most, over the segments, of cover_of(distance)."""
    reach = ANIMAL_STROKE / 2.0 + 0.5
    cells = {}
    for pts, closed in subs:
        segs = list(zip(pts, pts[1:]))
        if closed:
            segs.append((pts[-1], pts[0]))
        if len(pts) == 1:
            segs = [(pts[0], pts[0])]
        for a, b in segs:
            for j in range(int(math.floor(min(a[1], b[1]) - reach)), int(math.floor(max(a[1], b[1]) + reach)) + 1):
                for i in range(int(math.floor(min(a[0], b[0]) - reach)), int(math.floor(max(a[0], b[0]) + reach)) + 1):
                    c = cover_of(seg_distance(i + 0.5, j + 0.5, a, b), ANIMAL_STROKE)
                    if c and c > cells.get((i, j), 0):
                        cells[(i, j)] = c
    return cells


def fill_cover(subs):
    """{(i, j): 0 to 1}: the coverage of the closed subpaths together (an open one is closed), nonzero winding, from
    SUPERSAMPLE x SUPERSAMPLE sub-points a pixel."""
    edges = []
    for pts, _ in subs:
        if len(pts) < 3:
            continue
        for a, b in zip(pts, pts[1:] + pts[:1]):
            if a[1] != b[1]:
                edges.append((a, b))
    if not edges:
        return {}
    S = SUPERSAMPLE
    y0 = int(math.floor(min(min(a[1], b[1]) for a, b in edges)))
    y1 = int(math.ceil(max(max(a[1], b[1]) for a, b in edges)))
    counts = {}
    for sy in range(y0 * S, y1 * S):
        y = (sy + 0.5) / S
        cross = []
        for a, b in edges:
            lo, hi = (a[1], b[1]) if a[1] < b[1] else (b[1], a[1])
            if lo <= y < hi:
                cross.append((a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1]), 1 if b[1] > a[1] else -1))
        cross.sort()
        wind = 0
        for k, (x, d) in enumerate(cross[:-1]):
            wind += d
            if wind != 0:
                nx = cross[k + 1][0]
                c0, c1 = int(math.ceil(x * S - 0.5)), int(math.ceil(nx * S - 0.5))
                for sx in range(c0, c1):
                    key = (sx // S, sy // S)
                    counts[key] = counts.get(key, 0) + 1
    return {k: v / float(S * S) for k, v in counts.items()}


def rasterise(pose):
    """The pose's layers, each a mask (col0, row0, w, h, rows) in pixels from the anchor or None: ink, accent, shadow.
    The shapes go on in paint order. A fill of coverage c multiplies the ink and the accent by (1 - c) (black takes away
    what is under it), the accent fill then adding c to the accent. A stroke of cover c (times its opacity) adds to its own
    layer as layer + c (1 - layer) and takes from the other of ink and accent as other (1 - c); the shadow stands apart."""
    layer = {'ink': {}, 'accent': {}, 'shadow': {}}
    for subs, fill, stroke, opacity in pose.device():
        if fill:
            assert fill in ('black', 'accent')
            for p, c in fill_cover(subs).items():
                c *= opacity
                for name in ('ink', 'accent'):
                    if p in layer[name]:
                        layer[name][p] *= (1.0 - c)
                if fill == 'accent':
                    a = layer['accent'].get(p, 0.0)
                    layer['accent'][p] = a + c * (1.0 - a)
        if stroke:
            assert stroke in ('ink', 'accent', 'shadow')
            other = {'ink': 'accent', 'accent': 'ink'}.get(stroke)
            for p, c in stroke_cover(subs).items():
                c = c / 255.0 * opacity
                v = layer[stroke].get(p, 0.0)
                layer[stroke][p] = v + c * (1.0 - v)
                if other and p in layer[other]:
                    layer[other][p] *= (1.0 - c)
    return {name: mask_of(layer[name]) for name in LAYERS}


def mask_of(layer):
    """A layer {(i, j): 0..1} as bytes, trimmed to its ink: (col0, row0, w, h, rows), or None when there is none."""
    cells = {}
    for p, v in layer.items():
        b = int(v * 255 + 0.5)
        if b >= COVER_FLOOR:
            cells[p] = min(b, 255)
    if not cells:
        return None
    cols = [i for i, _ in cells]
    rows = [j for _, j in cells]
    c0, c1, r0, r1 = min(cols), max(cols), min(rows), max(rows)
    data = [[cells.get((c0 + i, r0 + j), 0) for i in range(c1 - c0 + 1)] for j in range(r1 - r0 + 1)]
    return (c0, r0, c1 - c0 + 1, r1 - r0 + 1, data)


# ---------------------------------------------------------------- the cover as stored: one byte a pixel, or two to a byte

def level16(c):
    """A cover byte at 16 levels: 0 to 15 (the level times 17 is what the unit paints)."""
    return min(15, (c + 8) >> 4)


def pack(rows, bits=None):
    """A mask's cover bytes as stored: COVER_BITS 8 the bytes themselves; 4 the cover at 16 levels, the first pixel of each
    pair in the high half, an odd count padded with a 0 pixel."""
    flat = [v for r in rows for v in r]
    if (bits or COVER_BITS) == 8:
        return flat
    nib = [level16(v) for v in flat]
    if len(nib) & 1:
        nib.append(0)
    return [(nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2)]


def unpack4(stored, n):
    """What eq_unpack4 makes of stored bytes: n pixels (n even), each level times 17."""
    out = []
    for b in stored[:n >> 1]:
        out.extend([(b >> 4) * 17, (b & 15) * 17])
    return out


def check_pack(rows):
    """The 4-bit form of a mask, packed and unpacked, equals the mask at 16 levels (checked on every run, whatever
    COVER_BITS is, so the form is known to work before it is needed)."""
    flat = [v for r in rows for v in r]
    stored = pack(rows, 4)
    n = len(flat) + (len(flat) & 1)
    back = unpack4(stored, n)
    assert len(stored) == n // 2 and back[:len(flat)] == [level16(v) * 17 for v in flat] and all(v == 0 for v in back[len(flat):]), \
        "the 4-bit packing does not give the mask back at 16 levels"


# ---------------------------------------------------------------- the drawings

WHALE_SCALE = 0.52           # board O's scale for the whale: blue, huge
WHALE_BODY = ('M-34,0 C-34,-14 -12,-17 6,-12 C16,-9 24,-5 30,-4 L46,-17 C45,-10 44,-3 49,6 C41,3 35,4 31,7 '
              'C20,15 -6,16 -21,12 C-30,10 -34,6 -34,0 Z')


def whale_spray(p, phase, strength):
    """The spray, in the band's colour: the only part of the whale that changes with the pose (D-09). Its stem stands in the
    body (the body's black fill takes away what is inside it), at x -14. Strength 1 to 3 is a taller spray with more drops."""
    s = strength
    if phase == 'build':
        if s == 1:                                       # the small Y
            p.path('M-14,-13 V-24 M-14,-24 l-5,-5 M-14,-24 l5,-5', 'accent')
        elif s == 2:                                     # a stem and a drop
            p.path('M-14,-13 V-23', 'accent')
            p.dot(-14, -28, 'accent')
        else:
            p.path('M-14,-13 V-27', 'accent')
            p.dot(-14, -32, 'accent')
            p.dot(-14, -37, 'accent')
    elif phase == 'peak':
        top = {1: -21, 2: -26, 3: -31}[s]
        arms = {1: 6, 2: 8, 3: 10}[s]
        p.path('M-14,-13 V%d' % top, 'accent')
        for side in (-1, 1):                             # two curved branches, falling outwards
            p.path('M-14,%d Q%g,%d %g,%d' % (top, -14 + side * arms * 0.45, top - 7, -14 + side * arms, top + 2), 'accent')
        drops = {1: [(-14, top - 7), (-14 - arms - 2, top - 3), (-14 + arms + 2, top - 3)],
                 2: [(-14, top - 7), (-14, top - 13), (-14 - arms, top - 7), (-14 + arms, top - 7), (-14 - arms - 4, top - 1),
                     (-14 + arms + 4, top - 1)],
                 3: [(-14, top - 7), (-14, top - 13), (-14, top - 19), (-14 - arms, top - 7), (-14 + arms, top - 7),
                     (-14 - arms - 4, top - 1), (-14 + arms + 4, top - 1), (-14 - arms * 0.5, top - 14), (-14 + arms * 0.5, top - 14)]}[s]
        for x, y in drops:
            p.dot(x, y, 'accent')
    else:                                                # settle: the spray falls
        if s == 1:
            p.path('M-14,-13 V-19', 'accent')
            p.dot(-20, -22, 'accent')
            p.dot(-8, -22, 'accent')
        elif s == 2:
            p.path('M-14,-13 V-21', 'accent')
            for x, y in [(-21, -23), (-7, -23), (-25, -17), (-3, -17)]:
                p.dot(x, y, 'accent')
        else:
            p.path('M-14,-13 V-25 M-14,-25 Q-18,-27 -22,-21 M-14,-25 Q-10,-27 -6,-21', 'accent')
            for x, y in [(-27, -17), (-1, -17), (-14, -31), (-22, -30), (-6, -30)]:
                p.dot(x, y, 'accent')


def whale(pose_no, k=1.0):
    """The whale, our own drawing: facing left, the head at the left and the tail fin at the right. The body (black fill,
    outline, mouth and eye) is the same in every pose; the belly lines and the spray are in the band's colour. Design units;
    the anchor is its origin. The spray is drawn first, so the body's fill and outline take away what is under them and the
    ink is the same mask in every pose."""
    p = Pose(WHALE_SCALE * k)
    if pose_no >= 1:
        phase = ('build', 'peak', 'settle')[(pose_no - 1) // 3]
        whale_spray(p, phase, (pose_no - 1) % 3 + 1)
    p.path(WHALE_BODY, 'ink', fill='black')
    p.path('M-34,2 Q-24,7 -12,4')
    p.circle(-22, -3, 1.6)
    p.path('M-26,8 H-6 M-22,11 H0', 'accent')
    return p


def loop_of(pose_no):
    """(phase, strength) of a loop pose 1 to 9: ('build' | 'peak' | 'settle', 1 to 3); (None, 0) for the rest pose."""
    if 1 <= pose_no <= 9:
        return ('build', 'peak', 'settle')[(pose_no - 1) // 3], (pose_no - 1) % 3 + 1
    return None, 0


def lerp(a, b, t):
    return a + (b - a) * t


TIGER_SCALE = 0.62           # board O's scale for the tiger: ochre, a big cat
TIGER_BODY = 'M-18,-8 C-8,-12 12,-12 20,-6 C24,-2 22,4 18,6 H-18 C-22,2 -22,-4 -18,-8 Z'


def tiger(pose_no, k=1.0):
    """The tiger, our own drawing: facing left, the head at the left. Its action is the crouch (board O): BUILD and SETTLE a
    half crouch (the body lowered and flattened, the head lowered, the front legs angled), PEAK the full crouch (the body
    lowered by 9 and flattened to 0.8, the legs splayed, the tail up). The strength is how much of board O's crouch: a third,
    two thirds, all of it (D-09). The feet stay at design y 17 in every pose: the body lowers, the legs bend."""
    p = Pose(TIGER_SCALE * k)
    phase, s = loop_of(pose_no)
    f = s / 3.0
    if phase == 'peak':
        lower, flat, head_dx, head_dy, splay_front, splay_rear, tail = 9 * f, 0.2 * f, -2 * f, 9 * f, 8 * f, 8 * f, f
    elif phase:
        lower, flat, head_dx, head_dy, splay_front, splay_rear, tail = 4 * f, 0.1 * f, -1 * f, 4 * f, 4 * f, 0.0, 0.4 * f
    else:
        lower = flat = head_dx = head_dy = splay_front = splay_rear = tail = 0.0
    sy = 1.0 - flat
    under = 6 * sy + lower                                   # the body's underside, after the crouch
    for x in (-14, -8):                                      # the legs first: the body's fill takes away what is under it
        p.path('M%g,%g L%g,17' % (x, under - 1, x - splay_front), 'ink')
    for x in (10, 16):
        p.path('M%g,%g L%g,17' % (x, under - 1, x + splay_rear), 'ink')
    ty = -4 * sy + lower                                     # the tail's root, on the body's rear
    p.path('M22,%g Q%g,%g %g,%g' % (ty, lerp(34, 38, tail), lerp(-10, -1, tail) + lower * 0.5, lerp(32, 38, tail), lerp(-22, -26, tail)), 'ink')
    p.push([('translate', 0, lower), ('scale', 1, sy)])
    p.path(TIGER_BODY, 'ink', fill='black')
    p.path('M-10,-10 L-8,-3 M-2,-11 L0,-4 M7,-10 L9,-3 M14,-8 L15,-2', 'accent')     # the stripes
    p.pop()
    hx, hy = -24 + head_dx, -8 + head_dy
    p.circle(hx, hy, 8, 'ink', fill='black')
    p.path('M%g,%g l-1,-7 l6,3 M%g,%g l1,-7 l5,5' % (hx - 4, hy - 7, hx + 5, hy - 7), 'ink')      # the ears
    p.circle(hx - 2, hy - 1, 1.2)                            # the eye
    p.path('M%g,%g l3,1' % (hx - 7, hy + 3))                 # the nose
    p.path('M%g,%g l0,3 M%g,%g l2,2' % (hx - 1, hy - 7, hx + 4, hy - 4), 'accent')     # the forehead's stripes
    return p


RABBIT_SCALE = 0.95          # board O's scale for the rabbit: grey, small
RABBIT_SHADOW_RX = {1: 6, 2: 8, 3: 10}               # the shadow on the line: wider for a higher hop (pixels)
RABBIT_HOP = {1: -10, 2: -21, 3: -32}                # the pose's dy at PEAK: a higher hop for a louder band (D-09), pixels
RABBIT_DUST = [(-18, 6), (21, 6), (-24, 2), (27, 2)]  # the dust rings of SETTLE, 2, 3 and 4 of them by strength


def rabbit(pose_no, shift=0, k=1.0):
    """The rabbit, our own drawing: facing left. It hops: BUILD the squash (1.1 x 0.82 about the feet), PEAK in the air as one
    stretched body shared by the three strengths (the height is the pose's dy), with a shadow on the ground line under it that
    is wider the higher the hop, SETTLE the squash 1.1 x 0.84 with small dust rings, 2, 3, 4 by strength. `shift` is the
    design-to-anchor row shift the generator works out from REST, which puts the shadow on the line whatever the hop."""
    s = RABBIT_SCALE * k
    p = Pose(s)
    phase, st = loop_of(pose_no)
    if phase == 'build':
        p.push([('translate', 0, 10), ('scale', 1.1, 0.82), ('translate', 0, -10)])
    elif phase == 'settle':
        p.push([('translate', 0, 10), ('scale', 1.1, 0.84), ('translate', 0, -10)])
    elif phase == 'peak':
        p.push([('rotate', -8, 0, 4), ('scale', 0.92, 1.15)])
    for cx, rot in ((-9, -8), (-2, 10)):                 # the ears, behind the head
        p.ellipse(cx, -24, 3, 9, rot, 'ink', 'black')
    p.ellipse(4, 2, 11, 8, 0.0, 'ink', 'black')          # the body
    p.circle(15, 0, 3, 'ink', fill='black')              # the tail
    p.circle(-7, -9, 6, 'ink', fill='black')             # the head
    p.circle(-9, -10, 1)                                 # the eye
    if phase == 'peak':                                  # the feet trail behind
        p.path('M-4,8 L-9,12 M3,9 L-2,13 M9,9 L20,12 M13,6 L25,8')
    else:
        p.path('M-4,10 h6 M8,10 h6')
    for cx, rot in ((-9, -8), (-2, 10)):                 # the ears' inner lines, in the band's colour
        p.push([('rotate', rot, cx, -24)])
        p.path('M%g,-29 V-19' % cx, 'accent')
        p.pop()
    if phase:
        p.pop()
    if phase == 'peak':                                  # the shadow: centred on the line (row 160) whatever the hop
        p.ellipse(0, (shift + 1 - RABBIT_HOP[st]) / s, RABBIT_SHADOW_RX[st] / s, 1.0 / s, 0.0, 'shadow')
    if phase == 'settle':
        for x, y in RABBIT_DUST[:st + 1]:
            p.circle(x, y, 2.2, 'accent')
    return p


BIRD_SCALE = 0.95            # board O's scale for the bird: red, tiny
BIRD_NOTES = [(-30, -24), (-40, -14), (-26, -35)]    # the notes, in the order they appear: 1, 2, 3 by strength


def bird_note(p, x, y, opacity=1.0):
    """A note in the band's colour: a filled head, a stem and a flag."""
    p.circle(x, y, 2.2, 'accent', fill='accent', opacity=opacity)
    p.path('M%g,%g V%g q4,1 4,5' % (x + 2.2, y, y - 8), 'accent', opacity=opacity)


def bird(pose_no, k=1.0):
    """The bird, our own drawing, a flier anchored at its body's middle: facing left. It tweets: BUILD the beak opening and one
    small arc; PEAK the wing up, the beak wide, two arcs and the notes (1, 2, 3 by strength); SETTLE the notes drift up, fainter."""
    p = Pose(BIRD_SCALE * k)
    phase, st = loop_of(pose_no)
    p.path('M-2,7 V13 M3,7 V13')                         # the legs
    p.path('M10,0 L23,-4 M10,3 L23,5')                   # the tail
    p.ellipse(0, 0, 10, 7, 0.0, 'ink', 'black')          # the body
    p.circle(-10, -6, 5, 'ink', fill='black')            # the head
    p.circle(-11, -7, 1)                                 # the eye
    if phase == 'peak':
        p.path('M-2,-3 Q3,-15 13,-6 Q4,5 -2,-3', 'accent', fill='accent')     # the wing up
        p.path('M-15,-8 L-24,-8 L-15,-5 Z', 'accent', fill='accent')          # the beak wide: two parts
        p.path('M-15,-5 L-24,-2 L-15,-3 Z', 'accent', fill='accent')
    elif phase == 'build':
        p.path('M-2,-3 Q6,-9 13,2 Q4,5 -2,-3', 'accent', fill='accent')
        p.path('M-15,-8 L-22,-8 L-15,-5 Z', 'accent', fill='accent')          # the beak opening
        p.path('M-15,-5 L-22,-3 L-15,-3 Z', 'accent', fill='accent')
    else:
        p.path('M-2,-3 Q6,-9 13,2 Q4,5 -2,-3', 'accent', fill='accent')
        p.path('M-15,-7 L-23,-5 L-15,-3 Z', 'accent', fill='accent')          # the beak shut
    if phase == 'build':
        p.path('M-29,-9 Q-32,-6 -29,-3', 'accent')                            # one small arc
    elif phase == 'peak':
        p.path('M-29,-10 Q-33,-5 -29,0 M-33,-12 Q-39,-5 -33,2', 'accent')     # two arcs
        for x, y in BIRD_NOTES[:st]:
            bird_note(p, x, y)
    elif phase == 'settle':
        for i, (x, y) in enumerate(BIRD_NOTES[:st]):                          # drifting up, fainter
            bird_note(p, x - 2, y - 4, (0.6, 0.5, 0.5)[i])
    return p


ELEPHANT_SCALE = 0.6         # blue, huge: 0.6 to 1.5 times the whale's rest box (ANIM-02)
ELEPHANT_TRUNK_DOWN = ((-34, 1), (-43, 9), (-38, 16))       # the trunk hanging: root, bend, tip (design units); its tip is above the feet's row
ELEPHANT_TRUNK_UP = ((-34, -1), (-45, -3), (-41, -26))      # the trunk raised to trumpet
ELEPHANT_LIFT = {'build': {1: 0.30, 2: 0.40, 3: 0.50}, 'peak': {1: 0.70, 2: 0.85, 3: 1.00}, 'settle': {1: 0.30, 2: 0.40, 3: 0.50}}


def quadruped_legs(p, xs, top, bottom, w):
    """Legs as outlined rectangles of width w at the left edges xs, from top to bottom, drawn first: the body's fill takes away
    the part of them inside it."""
    for x in xs:
        p.shape(rect(x, top, x + w, bottom), True, 'ink', 'black')


def elephant(pose_no, k=1.0):
    """The elephant, our own drawing in board O's line style: facing left, black fill and an outline, the ear's inner line and the
    toes in the band's colour. It trumpets (D-03): BUILD the trunk half raised, PEAK the trunk up with sound arcs from its tip,
    SETTLE the trunk coming down, the arcs fainter; the strength is the trunk's height and the arcs, 1, 2, 3 (D-09). The feet
    stay where they are."""
    p = Pose(ELEPHANT_SCALE * k)
    phase, st = loop_of(pose_no)
    lift = ELEPHANT_LIFT[phase][st] if phase else 0.0
    quadruped_legs(p, (-16, -8, 6, 14), 8, 20, 6)
    p.path('M24,-4 L28,9')                                   # the tail
    root, bend, tip = [(lerp(a[0], b[0], lift), lerp(a[1], b[1], lift)) for a, b in zip(ELEPHANT_TRUNK_DOWN, ELEPHANT_TRUNK_UP)]
    p.shape(tube(qbez(root, bend, tip), 5.0, 3.6), True, 'ink', 'black')     # the trunk, behind the head
    p.ellipse(0, 0, 24, 14, 0.0, 'ink', 'black')             # the body
    p.circle(-26, -4, 10, 'ink', fill='black')               # the head
    p.ellipse(-20, -3, 6, 9, 0.0, 'ink', 'black')            # the ear
    p.circle(-29, -7, 1.0)                                   # the eye
    p.path('M-20,-8 Q-17,-3 -20,3', 'accent')               # the ear's inner line
    for x in (-13, -5, 9, 17):                               # the toes
        p.path('M%g,16 V18.5' % x, 'accent')
    if phase in ('peak', 'settle'):
        arcs_at(p, tip[0], tip[1], st, 1.0 if phase == 'peak' else 0.6)
    return p


RHINO_SCALE = 0.58           # blue, huge: 0.6 to 1.5 times the whale's rest box (ANIM-02)
RHINO_RAISE = {1: 3.0, 2: 5.0, 3: 7.0}                       # BUILD: how far the front leg is lifted (design units)
RHINO_DROP_PX = {1: 1.0, 2: 1.0, 3: 2.0}                     # PEAK: how far the body drops with the stamp, pixels (D-09, 1, 1, 2)
RHINO_PUFFS = [(-23, 15.5), (-28.5, 12.0), (-32, 15.5)]      # the dust at the front foot, 1, 2, 3 puffs by strength
RHINO_PUFFS_SETTLE = [(-25, 16.0), (-31, 14.0), (-35, 16.0)]


def rhino(pose_no, k=1.0):
    """The rhino, our own drawing in board O's line style: facing left, black fill and an outline, the horn's line and the toes in
    the band's colour. It stamps (D-03): BUILD a front leg lifted, PEAK the leg down and the body dropped by 1, 1, 2 px with dust
    puffs in the band's colour at the front foot, SETTLE the dust settling, fainter; the strength is the puffs, 1, 2, 3, and how
    high the leg was lifted (D-09). The drop is made by the drawing itself (the body lowered, the feet where they are), not by the
    pose's dy: a pose that sinks would put the feet below row 159."""
    s = RHINO_SCALE * k
    p = Pose(s)
    phase, st = loop_of(pose_no)
    drop = RHINO_DROP_PX[st] / s if phase == 'peak' else 0.0
    raised = RHINO_RAISE[st] if phase == 'build' else 0.0
    for x in (-8, 6, 14):
        p.shape(rect(x, 8, x + 6, 20), True, 'ink', 'black')
    if raised:                                                   # the front leg lifted, the foot swung forward
        p.shape([(-16, 8), (-10, 8), (-12 - raised * 0.5, 20 - raised), (-18 - raised * 0.5, 20 - raised)], True, 'ink', 'black')
    else:
        p.shape(rect(-16, 8, -10, 20), True, 'ink', 'black')
    p.path('M24,-4 L28,9')                                       # the tail
    p.push([('translate', 0, drop)])
    p.ellipse(0, 0, 24, 14, 0.0, 'ink', 'black')                 # the body
    p.circle(-26, -4, 10, 'ink', fill='black')                   # the head
    p.ellipse(-33, -1, 8, 6, 0.0, 'ink', 'black')                # the snout
    p.shape([(-37, -4), (-44, -15), (-31, -6)], True, 'ink', 'black')     # the horn
    p.circle(-22, -12, 3, 'ink', fill='black')                   # the ear
    p.circle(-27, -6, 1.0)                                       # the eye
    p.path('M-37,-7 L-41,-12', 'accent')                         # the horn's line
    p.pop()
    for x in (-5, 9, 17):                                        # the toes
        p.path('M%g,16 V18.5' % x, 'accent')
    p.path('M%g,%g V%g' % (-13 - raised * 0.5, 16 - raised, 18.5 - raised), 'accent')
    if phase == 'peak':
        for x, y in RHINO_PUFFS[:st]:
            p.circle(x, y, 2.4, 'accent')
    elif phase == 'settle':
        for x, y in RHINO_PUFFS_SETTLE[:st]:
            p.circle(x, y, 2.8, 'accent', opacity=0.6)
    return p


ZEBRA_SCALE = 0.62           # ochre, a big cat's class: 0.6 to 1.5 times the tiger's rest box (ANIM-02)
ZEBRA_KICK = {'build': {1: 4.0, 2: 6.0, 3: 8.0}, 'peak': {1: 20.0, 2: 35.0, 3: 50.0}, 'settle': {1: 8.0, 2: 14.0, 3: 20.0}}   # the hind legs' angle
ZEBRA_HEAD = {None: (-25.0, 0.0), 'build': (-40.0, 3.0), 'peak': (-35.0, 2.0), 'settle': (-30.0, 1.0)}      # the head's angle and drop


def zebra(pose_no, k=1.0):
    """The zebra, our own drawing in board O's line style: facing left, black fill and an outline, its stripes in the band's colour
    (seven on the body, four on the head). It kicks (D-03): BUILD the weight forward with the head down, PEAK the hind legs kicked
    back and up (about 20, 35, 50 degrees for strength 1, 2, 3) with motion lines in the band's colour (1, 2, 3), SETTLE the legs
    coming down. The front feet stay where they are."""
    p = Pose(ZEBRA_SCALE * k)
    phase, st = loop_of(pose_no)
    angle = ZEBRA_KICK[phase][st] if phase else 0.0
    head_rot, head_dy = ZEBRA_HEAD[phase]
    p.path('M20,-3 Q32,-10 30,-21')                              # the tail
    for x in (-14, -8):                                          # the front legs
        p.shape(rect(x, 7, x + 4, 17), True, 'ink', 'black')
    for x in (8, 14):                                            # the hind legs, kicked about the hip
        p.push([('rotate', -angle, x + 2, 8)])
        p.shape(rect(x, 7, x + 4, 17), True, 'ink', 'black')
        p.pop()
    p.ellipse(0, 0, 20, 9, 0.0, 'ink', 'black')                  # the body
    for i in range(7):                                           # seven stripes across the body
        x = -14.0 + i * 14.0 / 3.0
        h = 9.0 * math.sqrt(1.0 - (x / 20.0) ** 2) - 2.6
        p.path('M%g,%g L%g,%g' % (x - 0.8, -h, x + 0.8, h), 'accent')
    p.push([('translate', 0, head_dy), ('rotate', head_rot, -25, -7)])
    p.ellipse(-25, -7, 9, 6, 0.0, 'ink', 'black')                # the head
    p.shape([(-23, -11), (-21, -19), (-17, -10)], True, 'ink', 'black')   # the ear
    p.circle(-28, -9, 0.9)                                       # the eye
    for x in (-29.5, -26.0, -22.5, -19.0):                       # four stripes on the head
        h = 6.0 * math.sqrt(1.0 - ((x + 25.0) / 9.0) ** 2) - 2.6
        p.path('M%g,%g V%g' % (x, -7 - h, -7 + h), 'accent')
    p.pop()
    if phase == 'peak':                                          # motion lines behind the hooves, 1, 2, 3 by strength
        a = math.radians(angle)
        fx, fy = 11.0 + 10.0 * math.sin(a), 8.0 + 9.0 * math.cos(a)
        for i in range(st):
            p.path('M%g,%g h6' % (fx + 4.0, fy - 1.0 - 3.5 * i), 'accent')
    return p


LION_SCALE = 0.62            # ochre, a big cat's class: 0.6 to 1.5 times the tiger's rest box (ANIM-02)
LION_RAISE = {'build': 2.0, 'peak': 4.0, 'settle': 2.0}      # the head raised for the roar (design units)
LION_MOUTH = {'build': 2.0, 'peak': 3.0, 'settle': 2.0}      # the mouth's opening; PEAK adds half a unit a strength


def lion(pose_no, k=1.0):
    """The lion, our own drawing in board O's line style: the tiger's body and legs, a mane (a ring of points) round a smaller
    head, ears, a tail with its tuft; facing left; the mane's lines and the open mouth in the band's colour. It roars (D-03):
    BUILD the head raised and the mouth opening, PEAK the mouth wide with roar arcs, SETTLE the arcs fainter; the strength is the
    arcs, 1, 2, 3, and the mane's lines a little longer (D-09). The feet stay where they are."""
    p = Pose(LION_SCALE * k)
    phase, st = loop_of(pose_no)
    raise_ = LION_RAISE[phase] if phase else 0.0
    mouth = (LION_MOUTH[phase] + (0.5 * st if phase == 'peak' else 0.0)) if phase else 0.0
    hx, hy = -22.0, -6.0 - raise_
    for x in (-14, -8, 10, 16):                                  # the legs
        p.path('M%g,5 L%g,17' % (x, x))
    p.path('M22,-4 Q34,-10 32,-22')                              # the tail and its tuft
    p.circle(32, -24, 2.4, 'ink', fill='black')
    p.path(TIGER_BODY, 'ink', fill='black')
    tip = 14.0 + (0.6 * st if phase else 0.0)
    ring = []
    for i in range(32):                                          # the mane: 16 points
        a = math.radians(i * 360.0 / 32.0)
        r = tip if i % 2 == 0 else 11.5
        ring.append((hx + r * math.cos(a), hy + r * math.sin(a)))
    p.shape(ring, True, 'ink', 'black')
    for i in range(0, 32, 2):                                    # the mane's lines, longer with the strength
        a = math.radians(i * 360.0 / 32.0)
        p.path('M%g,%g L%g,%g' % (hx + 11.5 * math.cos(a), hy + 11.5 * math.sin(a), hx + (tip - 1.0) * math.cos(a), hy + (tip - 1.0) * math.sin(a)), 'accent')
    p.circle(hx, hy, 7, 'ink', fill='black')                     # the head
    for dx in (-4.0, 3.0):                                       # the ears
        p.circle(hx + dx, hy - 7, 2.5, 'ink', fill='black')
    p.circle(hx - 2, hy - 1, 1.0)                                # the eye
    if mouth:                                                    # the open mouth, a wedge in the band's colour
        p.shape([(hx - 3, hy + 2), (hx - 7 - mouth * 1.2, hy + 2 - mouth * 0.7), (hx - 7 - mouth * 1.2, hy + 2 + mouth * 1.1)], True, 'accent', 'accent')
    else:
        p.path('M%g,%g l3,1' % (hx - 7, hy + 3))                 # the nose
    if phase in ('peak', 'settle'):
        for i in range(st):                                      # the roar's arcs, 1, 2, 3
            r = 3.5 + 3.0 * i                                    # stays clear of the bigger whale's tail fin (x 200)
            cx, cy = hx - 10.5, hy + 2.0
            p.shape(arc(cx - r, cx + r, cy - r, cy + r, 150, 210), False, 'accent', None, 1.0 if phase == 'peak' else 0.6)
    return p


BEAR_SCALE = 0.62            # ochre, a big cat's class: 0.6 to 1.5 times the tiger's rest box (ANIM-02)
BEAR_REAR = {'build': {1: 5.0, 2: 7.0, 3: 9.0}, 'peak': {1: 15.0, 2: 30.0, 3: 45.0}, 'settle': {1: 8.0, 2: 15.0, 3: 22.0}}   # degrees about the hips


def bear(pose_no, k=1.0):
    """The bear, our own drawing in board O's line style: facing left; black fill and an outline, the ears' inner marks and the claws
    in the band's colour. It rears up (D-03): BUILD the weight back, PEAK up on its hind legs, the body turned by about 15, 30, 45
    degrees (strength 1, 2, 3), SETTLE coming down. The body is turned about the hips, the hind legs planted: the hind feet stay on
    their row. It has a gain (a low shelf), so the generator draws its BIG pose too (D-15)."""
    p = Pose(BEAR_SCALE * k)
    phase, st = loop_of(pose_no)
    angle = BEAR_REAR[phase][st] if phase else 0.0
    for x in (6, 13):                                            # the hind legs, planted
        p.shape(rect(x, 8, x + 5, 20), True, 'ink', 'black')
        p.path('M%g,17.5 V19' % (x + 2.5), 'accent')
    p.push([('rotate', angle, 15, 14)])
    for x in (-16, -9):                                          # the front legs
        p.shape(rect(x, 8, x + 5, 20), True, 'ink', 'black')
        p.path('M%g,17.5 V19' % (x + 2.5), 'accent')
    p.ellipse(0, 0, 22, 12, 0.0, 'ink', 'black')                 # the body
    p.circle(21, -2, 3, 'ink', fill='black')                     # the stub of a tail
    for x in (-26, -19):                                         # the ears, behind the head
        p.circle(x, -13, 3, 'ink', fill='black')
    p.circle(-22, -6, 8, 'ink', fill='black')                    # the head
    p.circle(-25, -7, 1.0)                                       # the eye
    p.path('M-29,-4 l2,1')                                       # the nose
    for x in (-26, -19):                                         # the ears' inner marks
        p.dot(x, -13, 'accent')
    p.pop()
    return p


HEDGEHOG_SCALE = 1.0         # grey, small: 0.6 to 1.5 times the rabbit's rest box (ANIM-02)
HEDGEHOG_SPIKES = 10
HEDGEHOG_LEN = 6.0           # a spike's rest length (design units)
HEDGEHOG_PEAK_LEN = {1: 1.3, 2: 1.6, 3: 2.0}                 # PEAK: the spikes' length against their rest length (D-09)
HEDGEHOG_BODY = (2.0, -7.0, 13.0, 11.0)                      # centre x, centre y, rx, ry of the body at rest


def hedgehog(pose_no, k=1.0):
    """The hedgehog, our own drawing in board O's line style: facing left, a round body with ten spikes along its back, a small
    head with a pointed nose, two small legs; the spikes' tips in the band's colour. It bristles (D-03): BUILD the body puffed a
    little, PEAK the spikes long and spread (1.3, 1.6 and 2.0 times their rest length for strength 1, 2, 3: D-09) and standing up
    from the back, SETTLE the spikes going down again. The legs and the head stay where they are, so the feet stay put."""
    p = Pose(HEDGEHOG_SCALE * k)
    phase, st = loop_of(pose_no)
    if phase == 'peak':
        length, lean, puff, a_hi, a_lo = HEDGEHOG_LEN * HEDGEHOG_PEAK_LEN[st], 6.0, 1.0, 168.0, 6.0
    elif phase == 'build':
        length, lean, puff, a_hi, a_lo = HEDGEHOG_LEN * 1.1, 32.0, 1.04 + 0.01 * st, 158.0, 14.0
    elif phase == 'settle':
        length, lean, puff, a_hi, a_lo = HEDGEHOG_LEN * (1.0 + 0.12 * st), 55.0, 1.0, 156.0, 12.0
    else:
        length, lean, puff, a_hi, a_lo = HEDGEHOG_LEN, 42.0, 1.0, 156.0, 14.0
    cx, cy, rx, ry = HEDGEHOG_BODY
    bottom = cy + ry
    rx, ry = rx * puff, ry * puff                            # puffed about the belly, which stays put
    cy = bottom - ry

    def on_body(a):
        t = math.radians(a)
        return (cx + rx * math.cos(t), cy - ry * math.sin(t))
    for x in (-8, 6):                                        # the legs, behind the body
        p.shape(rect(x, -1, x + 3.5, 6.5), True, 'ink', 'black')
    delta = 8.0
    tips = []
    for i in range(HEDGEHOG_SPIKES):                         # the spikes, from the front to the back
        a = a_hi + (a_lo - a_hi) * i / float(HEDGEHOG_SPIKES - 1)
        d = math.radians(a - lean)
        b0, b1, root = on_body(a - delta), on_body(a + delta), on_body(a)
        tip = (root[0] + length * math.cos(d), root[1] - length * math.sin(d))
        p.shape([b0, tip, b1], True, 'ink', 'black')
        tips.append((root, tip))
    p.ellipse(cx, cy, rx, ry, 0.0, 'ink', 'black')           # the body
    for root, tip in tips:                                   # the tips in the band's colour
        p.path('M%g,%g L%g,%g' % (lerp(root[0], tip[0], 0.62), lerp(root[1], tip[1], 0.62), tip[0], tip[1]), 'accent')
    p.path('M-10,-5 C-14,-9 -21,-6 -25,0 C-21,4 -14,5 -10,4 Z', 'ink', fill='black')    # the head with its pointed nose
    p.circle(-12, -7, 2.2, 'ink', fill='black')              # the ear
    p.circle(-18, -2, 0.9)                                   # the eye
    p.dot(-24.5, 0)                                          # the nose
    return p


CAT_SCALE = 1.0              # grey, small: 0.6 to 1.5 times the rabbit's rest box (ANIM-02)
CAT_ARCH = {'build': {1: 1.0, 2: 1.5, 3: 2.0}, 'peak': {1: 3.0, 2: 5.0, 3: 7.0}, 'settle': {1: 1.5, 2: 2.5, 3: 3.5}}   # how high the back rises (px, D-09)
CAT_TAIL_UP = {'build': {1: 0.2, 2: 0.3, 3: 0.4}, 'peak': {1: 0.7, 2: 0.85, 3: 1.0}, 'settle': {1: 0.3, 2: 0.4, 3: 0.5}}  # the tail's way from curled to up
CAT_TICKS = {1: [0.0], 2: [-4.0, 4.0], 3: [-7.0, 0.0, 7.0]}  # the fur ticks along the arched back (x in design units), 1, 2, 3 by strength
CAT_BODY = (0.0, -9.0, 13.0, 6.5)                            # centre x, centre y, rx, ry of the body


def cat(pose_no, k=1.0):
    """The cat, our own drawing from board M's small-animal template in board O's line style: body, head, short ears, eye, whiskers in
    the band's colour and a curled tail; drawn facing right, as the template is, and mirrored in x so that it faces left like every
    page animal. It arches its back (D-03): BUILD the back rising, PEAK the back arched high (3, 5, 7 px above rest for strength 1, 2,
    3: D-09) with the tail up and fur ticks in the band's colour (1, 2, 3), SETTLE coming down. The legs stay where they are."""
    p = Pose(CAT_SCALE * k)
    phase, st = loop_of(pose_no)
    arch = CAT_ARCH[phase][st] / (CAT_SCALE * k) if phase else 0.0
    up = CAT_TAIL_UP[phase][st] if phase else 0.0
    cx, cy, rx, ry = CAT_BODY
    p.push([('mirror',)])
    for x in (-9.5, -5.0, 4.0, 8.5):                         # the legs, behind the body
        p.shape(rect(x, -4, x + 3, 4), True, 'ink', 'black')
    root = (-12.0, cy - 1.0 - arch * 0.5)
    ctrl = (lerp(-25.0, -17.0, up), lerp(-11.0, -22.0, up) - arch * 0.5)
    tip = (lerp(-22.0, -14.0, up), lerp(-25.0, -35.0, up) - arch * 0.5)
    p.path('M%g,%g Q%g,%g %g,%g' % (root + ctrl + tip))      # the tail
    p.path('M%g,%g Q%g,%g %g,%g' % (tip[0], tip[1], tip[0] + 1.0, tip[1] - 3.0, tip[0] + 4.0, tip[1] - 2.0))   # its curl
    def back(x):                                             # the row of the top of the back at x
        e = max(0.0, 1.0 - ((x - cx) / rx) ** 2)
        return cy - ry * math.sqrt(e) - arch * e
    pts = []
    for x, y in arc(cx - rx, cx + rx, cy - ry, cy + ry, 0, 360)[:-1]:     # the body, its top half raised into the arch
        pts.append((x, y - arch * max(0.0, 1.0 - ((x - cx) / rx) ** 2)) if y < cy else (x, y))
    p.shape(pts, True, 'ink', 'black')
    hx, hy = 16.0, -15.0 + arch * 0.25                       # the head, a little lower for the arch
    p.circle(hx, hy, 5.5, 'ink', fill='black')
    p.shape([(hx - 4.0, hy - 3.5), (hx - 3.0, hy - 10.0), (hx + 1.5, hy - 5.0)], True, 'ink', 'black')    # the ears
    p.shape([(hx + 0.5, hy - 5.0), (hx + 4.0, hy - 10.0), (hx + 5.0, hy - 2.5)], True, 'ink', 'black')
    p.circle(hx + 2.5, hy - 1.0, 0.9)                        # the eye
    p.dot(hx + 5.2, hy + 1.0)                                # the nose
    p.path('M%g,%g L%g,%g M%g,%g L%g,%g' % (hx + 5.0, hy + 2.0, hx + 8.0, hy + 1.0, hx + 5.0, hy + 3.0, hx + 8.0, hy + 3.5), 'accent')   # whiskers
    if phase in ('peak', 'settle'):                          # fur ticks along the arched back
        for x in CAT_TICKS[st]:
            y = back(x)
            p.path('M%g,%g L%g,%g' % (x, y - 0.5, x + x * 0.08, y - 4.0), 'accent', opacity=1.0 if phase == 'peak' else 0.6)
    p.pop()
    return p


SQUIRREL_SCALE = 1.0         # grey, small: 0.6 to 1.5 times the rabbit's rest box (ANIM-02)
SQUIRREL_FLICK = {'build': {1: -8.0, 2: -11.0, 3: -14.0}, 'peak': {1: 20.0, 2: 40.0, 3: 60.0}, 'settle': {1: 8.0, 2: 14.0, 3: 20.0}}   # the tail's turn from rest (degrees)
SQUIRREL_PIVOT = (-9.0, -7.0)                                # the tail's root


def squirrel(pose_no, k=1.0):
    """The squirrel, our own drawing from board M's small-animal template in board O's line style: body, head, ear, eye and a big tail
    with its inner line in the band's colour; drawn facing right and mirrored in x so that it faces left like every page animal. It
    flicks its tail (D-03): BUILD the tail drawn back, PEAK the tail flicked up and over (20, 40 and 60 degrees from rest for
    strength 1, 2, 3) with motion lines in the band's colour (1, 2, 3), SETTLE the tail coming back. It has a gain (a high shelf), so
    the generator draws its BIG pose too (D-15). The legs stay where they are."""
    p = Pose(SQUIRREL_SCALE * k)
    phase, st = loop_of(pose_no)
    a = SQUIRREL_FLICK[phase][st] if phase else 0.0
    px, py = SQUIRREL_PIVOT
    p.push([('mirror',)])
    p.push([('rotate', a, px, py)])                          # the tail, behind the body, turned about its root
    p.ellipse(-14.0, -19.0, 6.5, 13.0, -12.0, 'ink', 'black')
    p.path('M-11,-11 Q-18,-19 -16,-29', 'accent')            # the tail's inner line
    p.pop()
    p.shape([(-7.0, -4.0), (-2.0, -4.0), (-2.0, 1.5), (1.5, 1.5), (1.5, 3.5), (-7.0, 3.5)], True, 'ink', 'black')     # the hind leg and its foot
    p.shape(rect(6.5, -6.0, 10.0, 3.5), True, 'ink', 'black')         # the front leg
    p.ellipse(0, -10, 10, 7, -25.0, 'ink', 'black')          # the body, tilted: the head is up
    p.circle(10.5, -19.5, 5.5, 'ink', fill='black')          # the head
    p.shape([(7.5, -23.0), (8.5, -28.5), (12.5, -24.0)], True, 'ink', 'black')     # the ear
    p.circle(12.5, -20.5, 0.8)                               # the eye
    p.dot(16, -18)                                           # the nose
    if phase == 'peak':                                      # motion lines behind the tail's tip, 1, 2, 3 by strength
        tip = math.degrees(math.atan2(-(-29.0 - py), -16.0 - px))      # the tip's angle about the root, 0 right, 90 up
        for i in range(st):
            r = 27.0 + 3.5 * i
            p.shape(arc(px - r, px + r, py - r, py + r, tip - a + 6.0, tip - a + 22.0), False, 'accent', None, 1.0)
    p.pop()
    return p


BAT_SCALE = 0.76             # red, tiny: 0.6 to 1.5 times the bird's rest box (ANIM-02)
BAT_BEAT = {'build': {1: 28.0, 2: 32.0, 3: 36.0}, 'peak': {1: -22.0, 2: -32.0, 3: -42.0}, 'settle': {1: 0.0, 2: 0.0, 3: 0.0}}   # the wings' turn about their roots (degrees, up is positive)
BAT_BOB = {1: -2, 2: -4, 3: -6}                              # the body's rise at PEAK: the pose's dy (px, D-09: a deeper beat is a higher bob)
BAT_WING = 'M-4,-4 Q-19,-21 -34,-6 Q-30,-2.5 -26.5,-4 Q-26,1 -22,3 Q-21,-0.5 -18,-1 Q-17,3 -12.5,5 Q-11,2 -8,2.5 Q-6,3.5 -4,5 Z'


def bat(pose_no, k=1.0):
    """The bat, our own drawing in board O's line style, a flier anchored at its body's middle, seen from the front: two wings, body, ears
    and eyes, the wings' ribs in the band's colour. It flaps (D-03): BUILD the wings raised, PEAK the wings beaten down (22, 32, 42
    degrees for strength 1, 2, 3) with the body bobbing up by the pose's dy (-2, -4, -6 px: D-09), SETTLE the wings level again.
    The same bat for LP 6, 12, 24 and 36 (D-02)."""
    p = Pose(BAT_SCALE * k)
    phase, st = loop_of(pose_no)
    angle = BAT_BEAT[phase][st] if phase else 0.0
    for side in (1, -1):                                     # the wings, behind the body: the left one, then its mirror
        p.push([('scale', side, 1), ('rotate', angle, -4, -1)])
        p.path(BAT_WING, 'ink', fill='black')
        p.path('M-5,-1 L-33,-5.5 M-5,-1 L-22,2.5 M-5,-1 L-12.5,4.5', 'accent')     # the ribs
        p.pop()
    p.path('M-2.5,6.5 V9.5 M2.5,6.5 V9.5')                   # the feet
    p.ellipse(0, 0, 5, 7, 0.0, 'ink', 'black')               # the body
    p.shape([(-4.0, -4.5), (-4.5, -12.0), (-0.5, -6.5)], True, 'ink', 'black')     # the ears
    p.shape([(0.5, -6.5), (4.5, -12.0), (4.0, -4.5)], True, 'ink', 'black')
    p.circle(-2, -2, 0.8)                                    # the eyes
    p.circle(2, -2, 0.8)
    return p


BUTTERFLY_SCALE = 1.0        # red, tiny: 0.6 to 1.5 times the bird's rest box (ANIM-02)
BUTTERFLY_OPEN = {'build': {1: 0.80, 2: 0.72, 3: 0.64}, 'peak': {1: 0.50, 2: 0.38, 3: 0.26}, 'settle': {1: 0.72, 2: 0.68, 3: 0.62}}   # the wings' width against open (D-09)
BUTTERFLY_RISE = {1: -3, 2: -6, 3: -9}                       # the body's rise at PEAK: the pose's dy (px, D-09)


def butterfly(pose_no, k=1.0):
    """The butterfly, our own drawing in board O's line style, a flier anchored at its body's middle, seen from above: four wings, a body and
    two antennae, spots on the wings in the band's colour. It beats its wings (D-03): BUILD the wings closing, PEAK the wings folded up
    narrow (to 0.50, 0.38, 0.26 of their width for strength 1, 2, 3) with a rise of the pose's dy (-3, -6, -9 px: D-09), SETTLE the wings
    opening again. The wings are narrowed about the body, their outlines keep their weight."""
    p = Pose(BUTTERFLY_SCALE * k)
    phase, st = loop_of(pose_no)
    sx = BUTTERFLY_OPEN[phase][st] if phase else 1.0
    p.push([('scale', sx, 1)])
    for side in (-1, 1):
        p.ellipse(side * 10.0, -7.0, 10.0, 7.5, -side * 25.0, 'ink', 'black')       # the upper wing
        p.ellipse(side * 7.0, 7.0, 6.5, 5.0, side * 15.0, 'ink', 'black')           # the lower wing
        p.circle(side * 12.0, -8.5, 2.4, 'accent', fill='accent')                   # the spots
        p.circle(side * 8.0, 7.0, 1.7, 'accent', fill='accent')
    p.pop()
    p.ellipse(0, 0, 1.8, 9.0, 0.0, 'ink', 'black')           # the body
    p.path('M-0.5,-8 Q-2,-14 -6,-16 M0.5,-8 Q2,-14 6,-16')   # the antennae
    return p


def qbez(p0, c, p1, n=16):
    """n + 1 points along the quadratic curve p0, c, p1."""
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * c[0] + t * t * p1[0], (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * c[1] + t * t * p1[1])
            for t in [k / float(n) for k in range(n + 1)]]


def tube(pts, w0, w1):
    """The outline (closed, one round cap at the end) of a tube of width w0 at the first point to w1 at the last, along pts:
    for a trunk, a neck, a tail drawn as a body with black fill."""
    n = len(pts)
    left, right = [], []
    tx = ty = 0.0
    for i, (x, y) in enumerate(pts):
        a, b = pts[max(i - 1, 0)], pts[min(i + 1, n - 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]
        length = math.hypot(tx, ty) or 1.0
        tx, ty = tx / length, ty / length
        w = lerp(w0, w1, i / float(n - 1)) / 2.0
        left.append((x - ty * w, y + tx * w))
        right.append((x + ty * w, y - tx * w))
    ex, ey = pts[-1]
    cap = [(ex + tx * w1 / 2.0, ey + ty * w1 / 2.0)]
    return left + cap + right[::-1]


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def arcs_at(p, cx, cy, count, opacity=1.0, first=5.0, step=4.0, a0=85.0, a1=135.0):
    """`count` sound arcs in the band's colour round (cx, cy), each a little wider than the last (1 to 3 by strength)."""
    for i in range(count):
        r = first + step * i
        p.shape(arc(cx - r, cx + r, cy - r, cy + r, a0, a1), False, 'accent', None, opacity)


# The pop (D-16): the rest pose drawn again at SQUASH or OVERSHOOT, about the feet of a ground animal and the anchor of a flier.
SQUASH, OVERSHOOT = 10, 11
POP_SCALE = {SQUASH: (1.15, 0.75), OVERSHOOT: (0.92, 1.12)}


def squashed(pose, sx, sy, fy):
    """The pose with every point moved to x * sx, fy + (y - fy) * sy (design units): the outline weight stays a device pixel count."""
    out = Pose(pose.s)
    out.shapes = [([([(x * sx, fy + (y - fy) * sy) for x, y in pts], closed) for pts, closed in subs], fill, stroke, opacity)
                  for subs, fill, stroke, opacity in pose.shapes]
    return out


def lowest(pose):
    """The lowest design y of the pose's shapes (not its shadow): where a ground animal's feet are."""
    return max(y for subs, fill, stroke, opacity in pose.shapes if stroke != 'shadow' for pts, closed in subs for x, y in pts)


# animal -> function(pose number) -> Pose or None (a pose not yet drawn). `shift` is the REST row shift of a ground animal. The
# BIG pose (D-15) is the REST pose again at BIG_SCALE times, only for the animals of GAIN_ANIMALS.
def drawing(animal, pose_no, shift=0):
    k = 1.0
    if pose_no in POP_SCALE:                             # the pop: the rest pose squashed or overshot about its feet (D-16)
        rest = drawing(animal, 0, shift)
        if rest is None:
            return None
        sx, sy = POP_SCALE[pose_no]
        return squashed(rest, sx, sy, 0.0 if animal in FLIERS else lowest(rest))
    if pose_no == BIG:
        if animal not in GAIN_ANIMALS:
            return None
        k, pose_no = BIG_SCALE, 0
    if pose_no > 9:
        return None
    if animal == 'whale':
        return whale(pose_no, k)
    if animal == 'elephant':
        return elephant(pose_no, k)
    if animal == 'rhino':
        return rhino(pose_no, k)
    if animal == 'zebra':
        return zebra(pose_no, k)
    if animal == 'lion':
        return lion(pose_no, k)
    if animal == 'bear':
        return bear(pose_no, k)
    if animal == 'hedgehog':
        return hedgehog(pose_no, k)
    if animal == 'cat':
        return cat(pose_no, k)
    if animal == 'squirrel':
        return squirrel(pose_no, k)
    if animal == 'tiger':
        return tiger(pose_no, k)
    if animal == 'rabbit':
        return rabbit(pose_no, shift, k)
    if animal == 'bird':
        return bird(pose_no, k)
    if animal == 'bat':
        return bat(pose_no, k)
    if animal == 'butterfly':
        return butterfly(pose_no, k)
    return None


def pose_dy(animal, pose_no):
    """The vertical offset of a pose from its animal's anchor, in whole pixels (the whale's peak sinks: only as far as it
    has room, so a whale on the line stays on it)."""
    if animal == 'whale' and 4 <= pose_no <= 6:
        return min(pose_no - 4, WHALE_LIFT)
    if animal == 'rabbit' and 4 <= pose_no <= 6:
        return RABBIT_HOP[pose_no - 3]
    if animal == 'bat' and 4 <= pose_no <= 6:
        return BAT_BOB[pose_no - 3]
    if animal == 'butterfly' and 4 <= pose_no <= 6:
        return BUTTERFLY_RISE[pose_no - 3]
    return 0


# ---------------------------------------------------------------- the header

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    sprites = []                     # (at, w, h, dx, dy)
    sprite_of = {}                   # (w, h, stored bytes) -> index
    cover = []
    comments = {}                    # at -> comment line
    poses = {}                       # (animal, pose) -> (ink, accent, shadow, dy)
    foot = []
    drawn = {}
    unpack_most = 1
    checked = set()
    for a, animal in enumerate(ANIMALS):
        ground = animal not in FLIERS
        # The rows a ground animal's REST pose is shifted by, so that its lowest ink row is the one its feet stand on; the shadow of
        # the rabbit is drawn from it too.
        shift = 0
        rest_pose = drawing(animal, 0)
        if ground and rest_pose:
            rest = rasterise(rest_pose)
            if rest['ink']:
                c0, r0, w, h, rows = rest['ink']
                shift = r0 + h - 1
        layers, shifts = {}, {}
        for q in range(POSES):
            pose = drawing(animal, q, shift)
            layers[q] = rasterise(pose) if pose else None
            shifts[q] = shift
            if (q == BIG or q in POP_SCALE) and ground and layers[q] and layers[q]['ink']:
                c0, r0, w, h, rows = layers[q]['ink']
                shifts[q] = r0 + h - 1               # the bigger animal's and the squashed one's feet are on the same row too
            if q == BIG and layers[q]:
                dx = BIG_DX.get(animal, 0)
                layers[q] = {n: (None if m is None else (m[0] + dx,) + m[1:]) for n, m in layers[q].items()}
        has_big = layers[BIG] is not None
        assert has_big == (animal in GAIN_ANIMALS and layers[0] is not None), \
            "%s: a BIG pose exists exactly for the drawn animals whose kind has a gain" % animal
        assert all((layers[q] is not None) == (layers[0] is not None) for q in POP_SCALE), \
            "%s: both pop poses (squash and overshoot) exist exactly for the drawn animals (D-16)" % animal
        lift = WHALE_LIFT if animal == 'whale' else 0
        foot.append(GROUND_ROW - lift if ground else FLY_Y)
        for q in range(POSES):
            ids = {'ink': NONE, 'accent': NONE, 'shadow': NONE}
            if layers[q]:
                for layer in LAYERS:
                    m = layers[q].get(layer)
                    if not m:
                        continue
                    c0, r0, w, h, rows = m
                    stored = pack(rows)
                    key = (w, h, c0, r0 - shifts[q], tuple(stored))     # the same bytes at another place are another sprite
                    if key not in sprite_of:
                        if (w, h, tuple(stored)) not in checked:
                            check_pack(rows)
                            checked.add((w, h, tuple(stored)))
                        at = len(cover)
                        cover.extend(stored)
                        comments[at] = "// %s %s %s: %d x %d" % (animal, POSE_NAMES[q], layer, w, h)
                        sprite_of[key] = len(sprites)
                        sprites.append((at, w, h, c0, r0 - shifts[q]))
                        if COVER_BITS == 4:
                            unpack_most = max(unpack_most, (w * h + 1) & ~1)
                    ids[layer] = sprite_of[key]
                    low = foot[a] + pose_dy(animal, q) + (r0 - shifts[q]) + h - 1
                    if ground and layer != 'shadow':
                        assert low <= GROUND_ROW, \
                            "%s %s: its %s reaches row %d, past the row the feet stand on" % (animal, POSE_NAMES[q], layer, low)
                    if layer == 'shadow':
                        assert foot[a] + pose_dy(animal, q) + (r0 - shifts[q]) >= GROUND_ROW - 1 and low <= GROUND_ROW + 2, \
                            "%s %s: its shadow is not on the ground line's rows" % (animal, POSE_NAMES[q])
                    top = foot[a] + pose_dy(animal, q) + (r0 - shifts[q])
                    assert top >= 60, "%s %s: its %s reaches up to row %d, above row 60" % (animal, POSE_NAMES[q], layer, top)
                drawn[animal] = drawn.get(animal, 0) + 1
            poses[(a, q)] = (ids['ink'], ids['accent'], ids['shadow'], pose_dy(animal, q))
    # The roster is complete (D-01, D-03, D-15, D-16): every one of the 14 animals has an ink sprite in REST, in the nine poses of its loop and in both
    # pops, and in the BIG pose exactly when its kind has a gain; no animal and no pose is left undrawn.
    for a, animal in enumerate(ANIMALS):
        for q in range(POSES):
            has = poses[(a, q)][0] != NONE
            want = (animal in GAIN_ANIMALS) if q == BIG else True
            assert has == want, "%s: pose %d (%s) %s: the roster is not complete" % (
                animal, q, POSE_NAMES[q], "has an ink sprite where it should have none" if has else "has no ink sprite")
    total = len(cover)
    print("sprites: %d, cover bytes: %d (limit %d)" % (len(sprites), total, ANIMAL_COVER_LIMIT))
    for animal in ANIMALS:
        if animal in drawn:
            print("  %s: %d poses drawn" % (animal, drawn[animal]))
    # The budget: the cover so far, and what it comes to for all fourteen at this rate (the animals whose rest pose has ink
    # are the ones drawn). A total or a projection above the limit is refused, before anything is written.
    n_drawn = sum(1 for a in range(len(ANIMALS)) if poses[(a, 0)][0] != NONE)
    assert n_drawn == len(ANIMALS), "the roster is not complete: %d of %d animals have a rest pose with ink" % (n_drawn, len(ANIMALS))
    projected = (total * len(ANIMALS) + n_drawn - 1) // n_drawn
    assert total <= ANIMAL_COVER_LIMIT and projected <= ANIMAL_COVER_LIMIT, \
        ("the cover (%d bytes, projected %d for all %d animals) is above the limit %d: set COVER_BITS = 4 (the cover at 16 levels, "
         "two pixels a byte: built and checked here, eq_page.h unpacks it) or draw smaller; the limit is not raised silently"
         % (total, projected, len(ANIMALS), ANIMAL_COVER_LIMIT))
    lines = ["// Made by gen_animals.py: do not edit by hand.", "#pragma once", "",
             "// The animals are our own stroke drawings in the style of the design boards, never traced from any device picture",
             "// or firmware graphic. Outline weight ANIMAL_STROKE = %s pixels." % repr(ANIMAL_STROKE),
             "// A sprite's cover is w x h pixels, row by row from the top, 0 none to 255 all of the colour (stored a byte a pixel",
             "// when EQ_ANIMAL_COVER_BITS is 8, two pixels a byte of 16 levels each when it is 4); dx, dy are its top left from",
             "// the animal's anchor (x EQ_SPOT_X of its band, y EQ_ANIMAL_FOOT_Y).", ""]
    lines.append("enum { " + ", ".join("EQ_%s = %d" % (n.upper(), i) for i, n in enumerate(ANIMALS)) + ", EQ_ANIMALS = %d };" % len(ANIMALS))
    lines.append("// Poses: 0 rest; 1 + (phase - 1) x 3 + (strength - 1) for phase 1 build, 2 peak, 3 settle and strength 1 to 3;")
    lines.append("// 10 squash and 11 overshoot (the pop of a new animal); 12 big (while its gain shows).")
    lines.append("enum { EQ_POSE_REST = 0, EQ_POSE_LOOP = 1, EQ_POSE_POP = 10, EQ_POSE_BIG = 12, EQ_POSES = %d, EQ_SPRITE_NONE = 0xffff };" % POSES)
    lines.append("// The room eq_paint_animal unpacks one sprite into at 4 bits (the largest w x h, made even); 1 at 8 bits.")
    lines.append("enum { EQ_ANIMAL_COVER_BITS = %d, EQ_ANIMAL_UNPACK_MOST = %d };" % (COVER_BITS, unpack_most))
    lines.append("")
    lines.append("struct EqSprite { unsigned at; unsigned char w, h; signed char dx, dy; };")
    lines.append("struct EqPose { unsigned short ink, accent, shadow; signed char dy; unsigned char pad; };")
    lines.append("")
    lines.append("static const unsigned char EQ_ANIMAL_COVER[%d] = {" % total)
    at = 0
    stops = sorted(comments)
    while at < total:
        lines.append(comments[at])
        stop = min([o for o in stops if o > at] + [total])
        for i in range(at, stop, 16):
            lines.append("    " + ", ".join("%d" % v for v in cover[i:min(i + 16, stop)]) + ",")
        at = stop
    lines.append("};")
    lines.append("")
    lines.append("static const EqSprite EQ_ANIMAL_SPRITES[%d] = {" % len(sprites))
    for k, (at, w, h, dx, dy) in enumerate(sprites):
        assert -128 <= dx <= 127 and -128 <= dy <= 127 and w <= 255 and h <= 255
        lines.append("    { %du, %d, %d, %d, %d }, // %d" % (at, w, h, dx, dy, k))
    lines.append("};")
    lines.append("")
    lines.append("static const EqPose EQ_ANIMAL_POSES[EQ_ANIMALS * EQ_POSES] = {")
    for a, animal in enumerate(ANIMALS):
        lines.append("    // %s" % animal)
        for q in range(POSES):
            ink, accent, shadow, dy = poses[(a, q)]
            lines.append("    { %d, %d, %d, %d, 0 }, // %s" % (ink, accent, shadow, dy, POSE_NAMES[q]))
    lines.append("};")
    lines.append("")
    lines.append("// The row of each animal's anchor: the row its rest pose's lowest ink stands on, or a flier's centre.")
    lines.append("static const int EQ_ANIMAL_FOOT_Y[EQ_ANIMALS] = { " + ", ".join("%d" % v for v in foot) + " };")
    lines.append("static const unsigned char EQ_ANIMAL_BAND[EQ_ANIMALS] = { " + ", ".join("%d" % v for v in BAND_OF) + " };")
    lines.append("static const char EQ_ANIMAL_NAMES[EQ_ANIMALS][10] = { " + ", ".join('"%s"' % n for n in ANIMALS) + " };")
    with open(os.path.join(here, "eq_animals.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines).rstrip("\n") + "\n")
    print("wrote eq_animals.h")
    print("cover: %d bytes, %d of %d animals drawn, projected for %d: %d (limit %d), COVER_BITS %d" %
          (total, n_drawn, len(ANIMALS), len(ANIMALS), projected, ANIMAL_COVER_LIMIT, COVER_BITS))


if __name__ == "__main__":
    main()
