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
COVER_BITS = 8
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


def whale(pose_no):
    """The whale, our own drawing: facing left, the head at the left and the tail fin at the right. The body (black fill,
    outline, mouth and eye) is the same in every pose; the belly lines and the spray are in the band's colour. Design units;
    the anchor is its origin. The spray is drawn first, so the body's fill and outline take away what is under them and the
    ink is the same mask in every pose."""
    p = Pose(WHALE_SCALE)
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


# animal -> function(pose number) -> Pose or None (a pose not yet drawn).
def drawing(animal, pose_no):
    if animal == 'whale' and pose_no <= 9:
        return whale(pose_no)
    if animal == 'tiger' and pose_no <= 9:
        return tiger(pose_no)
    return None


def pose_dy(animal, pose_no):
    """The vertical offset of a pose from its animal's anchor, in whole pixels (the whale's peak sinks: only as far as it
    has room, so a whale on the line stays on it)."""
    if animal == 'whale' and 4 <= pose_no <= 6:
        return min(pose_no - 4, WHALE_LIFT)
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
        layers = {}
        for q in range(POSES):
            pose = drawing(animal, q)
            layers[q] = rasterise(pose) if pose else None
        shift = 0
        rest = layers[0]
        if ground and rest and rest['ink']:
            c0, r0, w, h, rows = rest['ink']
            shift = r0 + h - 1               # the lowest ink row of the rest pose stands on the ground row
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
                    key = (w, h, tuple(stored))
                    if key not in sprite_of:
                        if key not in checked:
                            check_pack(rows)
                            checked.add(key)
                        at = len(cover)
                        cover.extend(stored)
                        comments[at] = "// %s %s %s: %d x %d" % (animal, POSE_NAMES[q], layer, w, h)
                        sprite_of[key] = len(sprites)
                        sprites.append((at, w, h, c0, r0 - shift))
                        if COVER_BITS == 4:
                            unpack_most = max(unpack_most, (w * h + 1) & ~1)
                    ids[layer] = sprite_of[key]
                    if ground and layer != 'shadow':
                        low = foot[a] + pose_dy(animal, q) + (r0 - shift) + h - 1
                        assert low <= GROUND_ROW, \
                            "%s %s: its %s reaches row %d, past the row the feet stand on" % (animal, POSE_NAMES[q], layer, low)
                drawn[animal] = drawn.get(animal, 0) + 1
            poses[(a, q)] = (ids['ink'], ids['accent'], ids['shadow'], pose_dy(animal, q))
    total = len(cover)
    print("sprites: %d, cover bytes: %d (limit %d)" % (len(sprites), total, ANIMAL_COVER_LIMIT))
    for animal in ANIMALS:
        if animal in drawn:
            print("  %s: %d poses drawn" % (animal, drawn[animal]))
    # The budget: the cover so far, and what it comes to for all fourteen at this rate (the animals whose rest pose has ink
    # are the ones drawn). A total or a projection above the limit is refused, before anything is written.
    n_drawn = sum(1 for a in range(len(ANIMALS)) if poses[(a, 0)][0] != NONE)
    assert n_drawn >= 1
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
