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
  ANIMAL_COVER_LIMIT  the most cover bytes all fourteen animals may take: the generator refuses a total above it, and a
                  projection for the whole roster above it from the animals drawn so far.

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
ANIMAL_COVER_LIMIT = 160000
assert 1 <= ANIMAL_COVER_LIMIT <= 200000

# The fourteen animals in the order of the ids of the header (D-01), each with its band.
ANIMALS = ['whale', 'elephant', 'rhino', 'tiger', 'zebra', 'lion', 'bear', 'rabbit', 'hedgehog', 'cat', 'squirrel',
           'bird', 'bat', 'butterfly']
BAND_OF = [0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3]
FLIERS = ('bird', 'bat', 'butterfly')
assert len(ANIMALS) == 14 and len(BAND_OF) == 14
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


class Pose:
    """The shapes of one pose, in the board's design units; `scale` is the group's scale to device pixels. A shape is a
    list of points and whether it is closed; a single point is a dot. Curves are flattened to segments of at most half a
    pixel after the scale."""

    def __init__(self, scale):
        self.s = scale
        self.shapes = []                 # (subpaths, stroke) in paint order; a subpath is (points, closed)

    def _flat(self, pts, n):
        out = []
        for i in range(1, n + 1):
            t = i / float(n)
            out.append(pts(t))
        return out

    def path(self, d, stroke='ink'):
        """An SVG-style path of M L H V C Q Z (and the same in lower case for relative moves), in design units."""
        import re
        tokens = re.findall(r'[MmLlHhVvCcQqZz]|-?\d*\.?\d+', d)
        subs, cur, closed = [], [], False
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
                c1 = (num(), num())
                e = (num(), num())
                p0 = (x, y)
                if rel:
                    c1, e = (x + c1[0], y + c1[1]), (x + e[0], y + e[1])
                n = seg_count(p0, c1, e)
                cur.extend(self._flat(lambda t: ((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * c1[0] + t * t * e[0],
                                                 (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * c1[1] + t * t * e[1]), n))
                x, y = e
            elif c == 'C':
                c1, c2, e = (num(), num()), (num(), num()), (num(), num())
                p0 = (x, y)
                if rel:
                    c1, c2, e = (x + c1[0], y + c1[1]), (x + c2[0], y + c2[1]), (x + e[0], y + e[1])
                n = seg_count(p0, c1, c2, e)
                cur.extend(self._flat(lambda t: ((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * c1[0] + 3 * (1 - t) * t * t * c2[0] + t ** 3 * e[0],
                                                 (1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * c1[1] + 3 * (1 - t) * t * t * c2[1] + t ** 3 * e[1]), n))
                x, y = e
            else:
                raise KeyError(cmd)
        if cur:
            subs.append((cur, False))
        self.shapes.append((subs, stroke))

    def circle(self, cx, cy, r, stroke='ink'):
        pts = arc(cx - r, cx + r, cy - r, cy + r, 0, 360)
        self.shapes.append(([(pts[:-1], True)], stroke))

    def dot(self, x, y, stroke='ink'):
        self.shapes.append(([([(x, y)], False)], stroke))

    def device(self):
        """The shapes in device pixels from the anchor: [(subpaths, stroke)]."""
        out = []
        for subs, stroke in self.shapes:
            out.append(([([(px * self.s, py * self.s) for px, py in pts], closed) for pts, closed in subs], stroke))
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
            for j in range(int(math.floor(min(a[1], b[1] ) - reach)), int(math.floor(max(a[1], b[1]) + reach)) + 1):
                for i in range(int(math.floor(min(a[0], b[0]) - reach)), int(math.floor(max(a[0], b[0]) + reach)) + 1):
                    c = cover_of(seg_distance(i + 0.5, j + 0.5, a, b), ANIMAL_STROKE)
                    if c and c > cells.get((i, j), 0):
                        cells[(i, j)] = c
    return cells


def rasterise(pose):
    """The pose's layers: {'ink': mask} where a mask is (col0, row0, w, h, rows) in pixels from the anchor, or None."""
    ink = {}
    for subs, stroke in pose.device():
        assert stroke == 'ink'
        for p, c in stroke_cover(subs).items():
            ink[p] = max(ink.get(p, 0.0), c / 255.0)
    return {'ink': mask_of(ink)}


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


# ---------------------------------------------------------------- the drawings

WHALE_SCALE = 0.52           # board O's scale for the whale: blue, huge


def whale(pose_no):
    """The whale, our own drawing: facing left, the head at the left and the tail fin at the right. Design units; the
    anchor is its origin."""
    p = Pose(WHALE_SCALE)
    p.path('M-34,0 C-34,-14 -12,-17 6,-12 C16,-9 24,-5 30,-4 L46,-17 C45,-10 44,-3 49,6 C41,3 35,4 31,7 '
           'C20,15 -6,16 -21,12 C-30,10 -34,6 -34,0 Z')
    p.path('M-34,2 Q-24,7 -12,4')
    p.circle(-22, -3, 1.6)
    return p


# animal -> function(pose number) -> Pose or None (a pose not yet drawn).
def drawing(animal, pose_no):
    if animal == 'whale' and pose_no <= 9:
        return whale(pose_no)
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
    sprites = []                     # (name, at, w, h, dx, dy)
    sprite_of = {}                   # (w, h, bytes) -> index
    cover = []
    comments = {}                    # at -> comment line
    poses = {}                       # (animal, pose) -> (ink, accent, shadow, dy)
    foot = []
    drawn = {}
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
                    key = (w, h, tuple(v for r in rows for v in r))
                    if key not in sprite_of:
                        at = len(cover)
                        for r in rows:
                            cover.extend(r)
                        comments[at] = "// %s %s %s: %d x %d" % (animal, POSE_NAMES[q], layer, w, h)
                        sprite_of[key] = len(sprites)
                        sprites.append((at, w, h, c0, r0 - shift))
                    ids[layer] = sprite_of[key]
                    if ground and layer != 'shadow':
                        low = foot[a] + pose_dy(animal, q) + (r0 - shift) + h - 1
                        assert low < GROUND_ROW + 1, \
                            "%s %s: its %s reaches row %d, past the row the feet stand on" % (animal, POSE_NAMES[q], layer, low)
                drawn[animal] = drawn.get(animal, 0) + 1
            poses[(a, q)] = (ids['ink'], ids['accent'], ids['shadow'], pose_dy(animal, q))
    total = len(cover)
    print("sprites: %d, cover bytes: %d (limit %d)" % (len(sprites), total, ANIMAL_COVER_LIMIT))
    for animal in ANIMALS:
        if animal in drawn:
            print("  %s: %d poses drawn" % (animal, drawn[animal]))
    assert total <= ANIMAL_COVER_LIMIT, "the cover is %d bytes, above the limit %d" % (total, ANIMAL_COVER_LIMIT)
    lines = ["// Made by gen_animals.py: do not edit by hand.", "#pragma once", "",
             "// The animals are our own stroke drawings in the style of the design boards, never traced from any device picture",
             "// or firmware graphic. Outline weight ANIMAL_STROKE = %s pixels." % repr(ANIMAL_STROKE),
             "// A sprite's cover is w x h bytes, row by row from the top, 0 none to 255 all of the colour; dx, dy are its top",
             "// left from the animal's anchor (x EQ_SPOT_X of its band, y EQ_ANIMAL_FOOT_Y).", ""]
    lines.append("enum { " + ", ".join("EQ_%s = %d" % (n.upper(), i) for i, n in enumerate(ANIMALS)) + ", EQ_ANIMALS = %d };" % len(ANIMALS))
    lines.append("// Poses: 0 rest; 1 + (phase - 1) x 3 + (strength - 1) for phase 1 build, 2 peak, 3 settle and strength 1 to 3;")
    lines.append("// 10 squash and 11 overshoot (the pop of a new animal); 12 big (while its gain shows).")
    lines.append("enum { EQ_POSE_REST = 0, EQ_POSE_LOOP = 1, EQ_POSE_POP = 10, EQ_POSE_BIG = 12, EQ_POSES = %d, EQ_SPRITE_NONE = 0xffff };" % POSES)
    lines.append("enum { EQ_ANIMAL_COVER_BITS = 8, EQ_ANIMAL_UNPACK_MOST = 1 };")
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
    print("wrote eq_animals.h: %d cover bytes (limit %d)" % (total, ANIMAL_COVER_LIMIT))


if __name__ == "__main__":
    main()
