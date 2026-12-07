#!/usr/bin/env python3
"""insert's page in the unit's own look: insert/insert.svg.make and insert/insert_face.h.

  python3 -I insert/tools/insert_face.py make [display]       writes the two files (display: a copy of the unit's content/display)
  python3 -I insert/tools/insert_face.py made OUT.svg [display]  the picture the unit makes, for a look on the computer (never into a repository)

`display` is a copy of the unit's own content/display (default: UNIT_DISPLAY). OPEN_FIELD (required)
names a checkout of open-field (its tools/picture_map.py and picture_make.py are read). The instructions are of the second
kind (open-field's docs/base.md): the unit puts the page together from its own delay.svg (the head and the black ground)
and presetbrowser.svg (the list's cursor); every letter is the unit's own, set by op1f_text_set on a placeholder of ours.
Nothing of the unit's pictures is written anywhere but the made picture.

One picture, three views, each a group the code shows or hides:
  vc  the chain: the track numbers, the cost, the chain's amount top right as a corner of TE's effect pages, the two
      slots as cards (A blue, B ochre) with an arrow between, the knobs' legend and the hints;
  vl  the list, as the unit lists its effects (the effect list of a sound: names in #3C6087 at a 22.5 px pitch, the
      cursor bar #0E1C26 behind the light name, a slider at x 280.3), each row's reason beside it when it is greyed;
  vo  a slot's page for insert's own effects and other packs' effects: TE's effect page, a knob's name in its corner
      in 10 px letters and its value under it in 35 px figures, the effect's name in the middle.
Text colours cannot change at run time, so a word that changes colour has a placeholder for each and the code sets
one and empties the other.
"""
import os, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OPEN_FIELD = os.environ.get('OPEN_FIELD') or sys.exit('insert_face: name a checkout of open-field in OPEN_FIELD')
sys.path.insert(0, str(Path(OPEN_FIELD) / 'tools'))
sys.path.insert(0, str(HERE))
os.environ.setdefault('TEFONT_DIR', os.environ.get('UNIT_DISPLAY', ''))
from te_compose import inter, inside, Pic, Page, at_move, text_box, check_words, made_picture, find_display, read_stock, path, rounded, line, te_width

ROOT = HERE.parents[1]
OUT_MAKE = ROOT / 'insert' / 'insert.svg.make'
OUT_H = ROOT / 'insert' / 'insert_face.h'

DELAY, BROWSER = ('delay.svg', 19475, 'c665bcb5'), ('presetbrowser.svg', 27205, 'dc050516')
NAMES = [DELAY]

# TE's palette (content/display/palette.svg)
LIGHT, VALUE, DIM, DARK, FAINT = '#CDD0C2', '#A2A4A6', '#5B6670', '#373D42', '#1E252B'
BLUE, OCHRE, GREY, RED = '#3C6087', '#8A653C', '#A2A4A6', '#E52817'
NAME_COL = ['#3C6087', '#8A653C', '#A2A4A6', '#E52817']      # a corner's name, by knob (blue, ochre, grey, red)
LIST_TEXT, CURSOR, SLIDER, SLIDER_BAR = '#3C6087', '#0E1C26', '#1E252B', '#2B4261'

# The chain view
DIG4 = [(22.0 + 34 * t, 5.0) for t in range(4)]               # four track numbers, 25 px, centred on x
DIG8 = [(20.0 + 27 * t + (12 if t >= 4 else 0), 7.0) for t in range(8)]   # eight, 20 px, centred on x
COST_X, COST_Y = 13.5, 43.0                                    # clear of the track marks
CHAIN_X = 465.0
CARD = {0: (13.0, 80.0, 225.0, 151.0), 1: (255.0, 80.0, 467.0, 151.0)}   # clear of the chain's amount above
AMT_DY = 54.0                                                  # a card's amount row: AMOUNT, its bar, the value, one line
BARS = {}                                                      # each card's bar (x, y, width), set by build()
LEGEND = [(60, 'a amount', BLUE), (180, 'b amount', OCHRE), (300, 'click: swap', GREY), (420, 'chain', RED)]
LEGEND_Y, HINT_Y, HINT2_Y = 157.0, 175.0, 193.0                # 6 px between rows (TE's list), 12 above the screen's edge
HINT = 'click: its page   shift + click: bypass'
HINT2 = 'press and turn: pick'
# The list view
ROWS, CUR_ROW, ROW_Y, ROW_DY, ROW_X = 8, 3, 36.0, 22.5, 148.0
SLIDE_X, SLIDE_TOP, SLIDE_BOT = 320.3, 36.0, 209.0
TAG_X = 332.0
# The slot's view: TE's effect page corners (delay.svg: RANGE, FEEDBACK, SPEED, INPUT), as amps lays them out
CORNER = {0: (13.5, 7.2, 13.5, 22.5, 'left'), 2: (461.0, 7.1, 467.5, 36.0, 'right'),
          1: (13.5, 122.5, 13.5, 145.0, 'left'), 3: (468.4, 122.6, 467.5, 145.0, 'right')}

KINDS = ['unit', 'pack', 'insert', 'bypass', 'no place', 'over budget', 'overload', 'pack: not ready']
SAMPLE_NAMES = ['terminal', 'flamingo', 'low-pass', 'juneaux', 'beignet', 'mother', 'footage', 'off', 'gone']
TAGS = ['unit', 'pack', 'insert', 'over budget', 'no place', 'not here']


def build(stock):
    dly = Pic(stock[0])
    p = Page(stock, NAMES)
    root_end = stock[0].index('>', stock[0].index('<svg')) + 1
    p.stretch(0, 0, root_end)                                # delay.svg's head
    p.part(0, dly.find('bg'))                                # and its black ground
    places, bars = {}, {}

    def hold(gid, x, y, colour, h, align, words):
        p.holder(gid, x, y, colour, h=h, align=align, words=words)
        box = [text_box(x, y, h, w, align) for w in words]
        if h != 15:                                          # measured 5-15 % wider at 10 and 35 px (os/display.md)
            def wider(b):
                more = (b[2] - b[0]) * 0.15 + 2
                if align == 'left':
                    return (b[0], b[1], b[2] + more, b[3])
                if align == 'right':
                    return (b[0] - more, b[1], b[2], b[3])
                return (b[0] - more / 2, b[1], b[2] + more / 2, b[3])
            box = [wider(b) for b in box]
        if h in (10, 35):                                    # 10 px letters take 12 rows from the placeholder's y, 35 px 37 (os/display.md)
            box = [(b[0], y, b[2], y + (12 if h == 10 else 37)) for b in box]
        places[gid] = list(zip(words, box))
        SIZE[gid] = h

    # ---------------- the chain
    p.group('vc')
    for t, (x, y) in enumerate(DIG4):
        hold('t4l%d' % t, x, y, LIGHT, 25, 'centre', [str(t + 1)])
        hold('t4d%d' % t, x, y, DIM, 25, 'centre', [str(t + 1)])
    for t, (x, y) in enumerate(DIG8):
        hold('t8l%d' % t, x, y, LIGHT, 20, 'centre', [str(t + 1)])
        hold('t8d%d' % t, x, y, DIM, 20, 'centre', [str(t + 1)])
    hold('cost', COST_X, COST_Y, DIM, 10, 'left', ['cost 145k / 145k'])
    hold('costr', COST_X, COST_Y, RED, 10, 'left', ['cost 145k / 145k'])
    hold('over', COST_X, COST_Y + 18, RED, 10, 'left', ['overload: turn a knob'])
    hold('chn', CHAIN_X, 7.1, RED, 10, 'right', ['chain'])
    hold('chng', CHAIN_X, 7.1, DIM, 10, 'right', ['chain'])
    hold('chv', CHAIN_X, 36.0, VALUE, 35, 'right', ['100'])
    hold('chvg', CHAIN_X, 36.0, DIM, 35, 'right', ['off'])
    for s, colour in ((0, BLUE), (1, OCHRE)):
        x0, y0, x1, y1 = CARD[s]
        c = 'ab'[s]
        for gid, col in (('f' + c, colour), ('f' + c + 'd', DARK)):
            p.group(gid, path(rounded(x0, y0, x1, y1, 4), col, w=1.3))
            p.end()
        hold('l' + c, x0 + 10, y0 + 5, colour, 10, 'left', [c])     # the slot's letter as a corner's name: 10 px, its colour
        hold('k' + c, x1 - 10, y0 + 5, DIM, 10, 'right', KINDS)
        for gid, col, h, y in (('n' + c, LIGHT, 25, 21.5), ('n' + c + 'g', DIM, 25, 21.5), ('n' + c + 's', LIGHT, 15, 26.5), ('n' + c + 'sg', DIM, 15, 26.5)):
            hold(gid, x0 + 10, y0 + y, col, h, 'left', SAMPLE_NAMES[:7] if h == 25 else ['a long name of pack'])
            room = x0 + 10 + (x1 - x0 - 20) + 1.9             # the code keeps a name to IF_NAME_ROOM, measured on the unit
            places[gid] = [(w, (b[0], b[1], min(b[2], room), b[3])) for w, b in places[gid]]
        hold('a' + c, x0 + 10, y0 + AMT_DY, colour, 10, 'left', ['amount'])
        hold('v' + c, x1 - 10, y0 + AMT_DY, LIGHT, 10, 'right', ['100'])
        left = int(max(b[2] for w, b in places['a' + c]) + GAP + 2)          # the bar between the word and the value
        right = int(min(b[0] for w, b in places['v' + c]) - GAP - 2)
        BARS[s] = bars[s] = (left, int(y0 + AMT_DY + 3), right - left)        # 6 px, in the middle of the letters' 12 rows
    mid = (CARD[0][1] + CARD[0][3]) / 2
    p.a(path('M231,%sH249M244,%sL249,%sL244,%s' % (mid, mid - 4, mid, mid + 4), DIM, w=1.3, cap='square'))
    for x, words, colour in LEGEND:
        hold('lg%d' % x, x, LEGEND_Y, colour, 10, 'centre', [words])
    hold('hint', 240, HINT_Y, DARK, 10, 'centre', [HINT])
    hold('hint2', 240, HINT2_Y, DARK, 10, 'centre', [HINT2])
    hold('only', 240, (CARD[0][1] + CARD[0][3]) / 2 - 9, DIM, 15, 'centre', ['tracks 1 to 4 only'])
    p.end()

    # ---------------- the list
    p.group('vl')
    hold('Lt', 13.5, 7.2, DIM, 10, 'left', ['track'])
    hold('Ln', 13.5, 22.5, VALUE, 35, 'left', ['8'])
    hold('Lsa', 13.5, 66.0, BLUE, 10, 'left', ['slot a'])
    hold('Lsb', 13.5, 66.0, OCHRE, 10, 'left', ['slot b'])
    hold('Lh1', 13.5, HINT_Y, DIM, 10, 'left', ['click: pick'])       # the chain's two hint lines
    hold('Lh2', 13.5, HINT2_Y, DIM, 10, 'left', ['help: back'])
    cy = ROW_Y + ROW_DY * CUR_ROW - 2
    p.a('<rect x="%s" y="%s" fill="%s" width="%s" height="%s"/>' % (ROW_X - 7.7, cy, CURSOR, 175, 20))   # TE's list cursor (presetbrowser.svg typecursor's size), the effect list's colour
    p.a(line(SLIDE_X, SLIDE_TOP, SLIDE_X, SLIDE_BOT, SLIDER, w=2, cap='square'))
    p.group('Lbar', line(SLIDE_X, SLIDE_TOP, SLIDE_X, SLIDE_BOT, SLIDER_BAR, w=2, cap='square'))
    p.end()
    for r in range(ROWS):
        y = ROW_Y + ROW_DY * r
        if r == CUR_ROW:
            hold('rc', ROW_X, y, LIGHT, 15, 'left', SAMPLE_NAMES)
        else:
            hold('r%d' % r, ROW_X, y, LIST_TEXT, 15, 'left', SAMPLE_NAMES)
            hold('d%d' % r, ROW_X, y, DARK, 15, 'left', SAMPLE_NAMES)
        hold('g%d' % r, TAG_X, y + 3, DIM, 10, 'left', TAGS)
    p.end()

    # ---------------- a slot's page
    p.group('vo')
    for k, (nx, ny, vx, vy, al) in CORNER.items():
        hold('on%d' % k, nx, ny, NAME_COL[k], 10, al, ['cutoff', 'level', 'res', 'feedback'])
        hold('ov%d' % k, vx, vy, VALUE, 35, al, ['19548', '-100', '100'])
    hold('oname', 240, 82, LIGHT, 25, 'centre', ['low-pass', 'flamingo', 'terminal'])
    hold('ocap', 240, 117, DIM, 10, 'centre', ['track 8 slot b'])
    # the bottom line, below TE's lower corners: the hint, or in its place a message (the code shows one of the two)
    hold('omsg', 240, HINT2_Y, RED, 10, 'centre', ['not ready: passes the sound', 'not on this unit'])
    hold('ohint', 240, HINT2_Y, DARK, 10, 'centre', ['help: back to the chain'])
    p.end()
    end = stock[0].rindex('</svg>')
    p.stretch(0, end, len(stock[0].rstrip()))                # delay.svg's last tag
    return p, places, bars


GAP = 3.0          # clear pixels kept around every text: from another text, a frame, a bar, a mark and the screen's edge
                   # (TE's tightest: a corner's 10 px name over its 35 px value, delay.svg's FEEDBACK)
ROW_GAP = 6.0      # clear pixels between two lines of the same size stacked one over the other (TE's effect list)
SIZE = {}          # each place's letter size, set by build()


def solids(view, digits=4):
    """What the code or the picture paints in a view besides text: (name, box). Cards are frames, checked apart."""
    out = []
    if view == 'vc':
        mids, y, half = ((DIG4, IF_MARK(4), 6) if digits == 4 else (DIG8, IF_MARK(8), 5))
        out += [('mark %d' % (t + 1), (x - half, y, x + half, y + 2)) for t, (x, _) in enumerate(mids)]
        for s in (0, 1):
            x, y0, w = bar_of(s)
            out.append(('bar %s' % 'ab'[s], (x, y0, x + w, y0 + 6)))
        mid = (CARD[0][1] + CARD[0][3]) / 2
        out.append(('arrow', (CARD[0][2] + 6, mid - 4.65, CARD[1][0] - 6, mid + 4.65)))
    if view == 'vl':
        out.append(('slider', (SLIDE_X - 1, SLIDE_TOP - 1, SLIDE_X + 1, SLIDE_BOT + 1)))
    return out


def IF_MARK(n):
    return DIG4[0][1] + 32 if n == 4 else DIG8[0][1] + 27


def bar_of(s):
    return BARS[s]


FRAME_IN, FRAME_OUT = 4.0, 5.0   # clear pixels from a card's frame: a text inside it, and a text outside it


def frame_faults(sub, gap=None):
    """A text in a card keeps FRAME_IN inside its frame; a text outside keeps FRAME_OUT from it."""
    bad = []
    for s, f in CARD.items():
        outer = (f[0] - 0.65, f[1] - 0.65, f[2] + 0.65, f[3] + 0.65)
        inner = (f[0] + 0.65, f[1] + 0.65, f[2] - 0.65, f[3] - 0.65)
        for key, items in sub.items():
            if key == 'only':
                continue                                     # shown instead of the cards
            for words, b in items:
                e = (b[0] - FRAME_IN, b[1] - FRAME_IN, b[2] + FRAME_IN, b[3] + FRAME_IN)
                o = (b[0] - FRAME_OUT, b[1] - FRAME_OUT, b[2] + FRAME_OUT, b[3] + FRAME_OUT)
                if inside(b, inner) and not inside(e, inner) or not inside(b, inner) and inter(o, outer):
                    bad.append('%s: %r too near card %s\'s frame' % (key, words, 'ab'[s]))
    return bad


def row_faults(sub, row_gap=ROW_GAP):
    """Two lines of one size, one over the other (their x ranges cross), keep row_gap clear rows between them."""
    bad, keys = [], list(sub)
    for i, a in enumerate(keys):
        for k in keys[i + 1:]:
            if SIZE.get(a) != SIZE.get(k) or SIZE.get(a) is None:
                continue
            for wa, ba in sub[a]:
                for wb, bb in sub[k]:
                    if ba[0] < bb[2] and bb[0] < ba[2] and max(ba[1], bb[1]) - min(ba[3], bb[3]) < row_gap \
                            and not (ba[1] < bb[3] and bb[1] < ba[3]):
                        bad.append('%s and %s: lines closer than %g px' % (a, k, row_gap))
    return sorted(set(bad))


def check(places, gap=GAP):
    views = {'vc': [], 'vl': [], 'vo': []}
    order = [k for k in places]
    # which view each place is in: by the order they were made
    cur = 'vc'
    for k in order:
        if k == 'Lt':
            cur = 'vl'
        if k == 'on0':
            cur = 'vo'
        views[cur].append(k)
    bad = []
    for v, keys in views.items():
        sub = {k: places[k] for k in keys}
        # the colour twins share a place on purpose: check one of each pair against the rest
        twins = {k for k in keys if k.endswith('g') and k[:-1] in sub or k.startswith('t4d') or k.startswith('t8d')
                 or k in ('costr', 'Lsb', 'chvg', 'chng', 'omsg') or (k.startswith('d') and k[1:].isdigit())}
        sub = {k: b for k, b in sub.items() if k not in twins}
        if v == 'vc':                                       # the two sets of track numbers never show together
            a = check_words({k: b for k, b in sub.items() if not k.startswith('t8')}, solids('vc', 4), gap)
            b = check_words({k: b for k, b in sub.items() if not k.startswith('t4')}, solids('vc', 8), gap)
            # a name and its smaller twin never show together either; 'only' stands in for the cards
            bad += [x for x in a + b if not ('na' in x and 'nas' in x or 'nb' in x and 'nbs' in x or 'only' in x)]
            bad += frame_faults(sub)
        else:
            bad += check_words(sub, solids(v), gap)
        bad += row_faults(sub)
    return sorted(set(bad))


def header(bars):
    from tefont import font
    f = font()
    lines = ['// Made by insert/tools/insert_face.py: do not edit.', '#pragma once',
             'enum { IF_ROWS = %d, IF_CUR_ROW = %d };' % (ROWS, CUR_ROW),
             '// the list\'s slider: its bar from y0 to y1 (1024ths of a pixel), moved and scaled by the code',
             'enum { IF_SLIDE_TOP = %d, IF_SLIDE_BOT = %d };' % (round(SLIDE_TOP * 1024), round(SLIDE_BOT * 1024)),
             '// each card\'s amount bar: x, y, width (pixels)',
             'static const short IF_BAR[2][3] = { %s };' % ', '.join('{ %d, %d, %d }' % tuple(int(v) for v in bars[s]) for s in (0, 1)),
             '// the track numbers: the middle of each figure (x) and the line of its mark (y), four and eight tracks']
    mids4 = [round(x) for x, y in DIG4]
    mids8 = [round(x) for x, y in DIG8]
    lines += ['static const short IF_MID4[4] = { %s };' % ', '.join(map(str, mids4)),
              'static const short IF_MID8[8] = { %s };' % ', '.join(map(str, mids8)),
              'enum { IF_MARK4_Y = %d, IF_MARK8_Y = %d, IF_NAME_ROOM = %d };' % (IF_MARK(4), IF_MARK(8), int(CARD[0][2] - CARD[0][0] - 20))]
    lines.append(fx_mark())
    return '\n'.join(lines) + '\n'


def fx_mark():
    """The tape screen's small 'fx' beside the tracks' boxes: our own two strokes a letter, drawn at 10 px like the unit's
    letters (1.5 px strokes, square caps), as cover bytes for op1f_paint_mask. Drawn here, not taken from the unit."""
    W, H, S = 15, 12, 4                                      # pixels, and supersampling
    import math
    strokes = [((1.5, 11.0), (1.5, 3.0)), ((1.5, 3.0), (2.5, 1.0)), ((2.5, 1.0), (5.0, 1.0)), ((0.0, 4.5), (4.5, 4.5)),
               ((7.5, 4.5), (13.5, 11.0)), ((13.5, 4.5), (7.5, 11.0))]
    half = 0.75
    cover = []
    for y in range(H):
        for x in range(W):
            n = 0
            for sy in range(S):
                for sx in range(S):
                    px, py = x + (sx + 0.5) / S, y + (sy + 0.5) / S
                    for (ax, ay), (bx, by) in strokes:
                        ax += 0.5; bx += 0.5; ay += 0.5; by += 0.5
                        dx, dy = bx - ax, by - ay
                        L = math.hypot(dx, dy)
                        ux, uy = dx / L, dy / L
                        t = (px - ax) * ux + (py - ay) * uy
                        d = abs((px - ax) * uy - (py - ay) * ux)
                        if -half <= t <= L + half and d <= half:
                            n += 1
                            break
            cover.append(min(255, round(255 * (n / (S * S)) ** 0.85)))
    rows = ['    ' + ', '.join('%3d' % v for v in cover[y * W:(y + 1) * W]) + ',' for y in range(H)]
    return 'enum { IF_FX_W = %d, IF_FX_H = %d };\nstatic const unsigned char IF_FX[IF_FX_W * IF_FX_H] = {\n%s\n};' % (W, H, '\n'.join(rows))


def make(display_arg=None):
    display = find_display(DELAY[0], display_arg)
    if display is None:
        sys.exit('insert_face: no copy of the unit\'s pictures (name one, or UNIT_DISPLAY)')
    p, places, bars = build(read_stock(display, NAMES))
    bad = check(places)
    for b in bad:
        print('insert_face: layout: %s' % b)
    if bad:
        sys.exit('insert_face: the layout check fails: nothing written')
    data = p.instructions()
    made = made_picture(data, display, 'insert_face')
    OUT_MAKE.write_bytes(data)
    OUT_H.write_text(header(bars))
    ours = sum(len(x[1].encode()) for x in p.pieces if x[0] == 'a')
    print('%s: %d bytes of instructions, %d of them ours; makes %d bytes; %d text places' % (OUT_MAKE.name, len(data), ours, len(made), len(p.texts)))
    return made


if __name__ == '__main__':
    if len(sys.argv) >= 2 and sys.argv[1] == 'make':
        make(sys.argv[2] if len(sys.argv) > 2 else None)
    elif len(sys.argv) >= 3 and sys.argv[1] == 'made':
        display = find_display(DELAY[0], sys.argv[3] if len(sys.argv) > 3 else None)
        p, places, bars = build(read_stock(display, NAMES))
        Path(sys.argv[2]).write_bytes(made_picture(p.instructions(), display, 'insert_face'))
    else:
        sys.exit(__doc__)
