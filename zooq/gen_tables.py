#!/usr/bin/env python3
"""Write eq_tables.h: the constant tables the EQ's filter code reads. Run it again after changing a number here.

  python3.12 -I gen_tables.py

  G[s]       tan(pi f / 44100) for f = 20 x 2^(s/24) Hz, s = 0 to STEPS-1, in 2^30ths (the step scale of the values)
  CUT_K[...] 1/Q of each section of the cuts, in 2^29ths: Butterworth sections, the last one's Q times a resonance
  RECIP[i]   a first guess of 1/y for y in [0.5, 1), 32 entries by y's top bits after its leading one, in 2^30ths
  BELL_K, SHELF_K  1/Q of the four Q presets, in 2^29ths
  GAIN_*[i]  for gain i (0 to 48: -12 to +12 dB in half dB, 24 is 0 dB), A = 10^(dB/40), signed, in 2^28ths:
             INVA 1/A, AMI A - 1/A, SQA sqrt A, ISQA 1/sqrt A, AM1 A - 1, A2 A^2, A2M1 A^2 - 1, A2MA A^2 - A
"""
import math
import os

RATE = 44100
STEPS = 232
# Butterworth sections of a cut of 2, 4 and 6 poles, lowest Q first: the last one is the resonant one.
BUTTERWORTH = {12: [1 / math.sqrt(2)], 24: [0.5411961, 1.3065630], 36: [0.5176381, 1 / math.sqrt(2), 1.9318517]}
RESONANCE = [1.0, 1.5, 2.5, 4.0]          # flat, mild, strong, extreme: the last section's Q times this
Q_MOST = 8.0
BELL_Q = [0.5, 1.0, 2.0, 4.0]             # bell, notch, band-pass: wide to narrow
SHELF_Q = [0.5, 0.7, 1.0, 1.4]            # shelves: gentle to a small bump at the corner
GAINS = 49                                # -12 to +12 dB in half dB
GAIN_ZERO = 24


def g_of(step):
    f = 20.0 * 2 ** (step / 24.0)
    return math.tan(math.pi * f / RATE)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    lines = ["// Made by gen_tables.py: do not edit by hand.", "#pragma once", ""]
    lines.append("enum { EQ_STEPS = %d };" % STEPS)
    g = [round(g_of(s) * 2 ** 30) for s in range(STEPS)]
    assert max(g) < 2 ** 32
    lines.append("static const unsigned EQ_G[EQ_STEPS] = {")
    for i in range(0, STEPS, 8):
        lines.append("    " + ", ".join("%du" % v for v in g[i:i + 8]) + ",")
    lines.append("};")
    lines.append("")
    # CUT_K[slope 0..2 for 12/24/36][resonance 0..3][section 0..2]; unused sections 0.
    lines.append("// 1/Q in 2^29ths: [12, 24, 36 dB/oct][flat, mild, strong, extreme][section]")
    lines.append("static const unsigned EQ_CUT_K[3][4][3] = {")
    for slope in (12, 24, 36):
        rows = []
        for r in RESONANCE:
            qs = list(BUTTERWORTH[slope])
            qs[-1] = min(qs[-1] * r, Q_MOST)
            ks = [round(2 ** 29 / q) for q in qs] + [0] * (3 - len(qs))
            rows.append("{ " + ", ".join("%du" % k for k in ks) + " }")
        lines.append("    { " + ", ".join(rows) + " },")
    lines.append("};")
    lines.append("")
    # 1/y for y = (32 + i + 0.5) / 64, y in [0.5, 1): 1/y in (1, 2], in 2^30ths.
    recip = [round(2 ** 30 / ((32 + i + 0.5) / 64)) for i in range(32)]
    lines.append("static const unsigned EQ_RECIP[32] = {")
    lines.append("    " + ", ".join("%du" % v for v in recip[:16]) + ",")
    lines.append("    " + ", ".join("%du" % v for v in recip[16:]) + ",")
    lines.append("};")
    lines.append("")
    lines.append("// 1/Q of the Q presets, in 2^29ths")
    lines.append("static const unsigned EQ_BELL_K[4] = { " + ", ".join("%du" % round(2 ** 29 / q) for q in BELL_Q) + " };")
    lines.append("static const unsigned EQ_SHELF_K[4] = { " + ", ".join("%du" % round(2 ** 29 / q) for q in SHELF_Q) + " };")
    lines.append("")
    lines.append("// Gain i (0 to %d, %d is 0 dB, half a dB a step): A = 10^(dB/40), signed, in 2^28ths" % (GAINS - 1, GAIN_ZERO))
    lines.append("enum { EQ_GAINS = %d, EQ_GAIN_ZERO = %d };" % (GAINS, GAIN_ZERO))
    tables = {
        "INVA": lambda a: 1 / a, "AMI": lambda a: a - 1 / a, "SQA": lambda a: math.sqrt(a), "ISQA": lambda a: 1 / math.sqrt(a),
        "AM1": lambda a: a - 1, "A2": lambda a: a * a, "A2M1": lambda a: a * a - 1, "A2MA": lambda a: a * a - a,
    }
    for name, fn in tables.items():
        vals = []
        for i in range(GAINS):
            a = 10 ** (((i - GAIN_ZERO) / 2.0) / 40.0)
            v = round(fn(a) * 2 ** 28)
            assert -2 ** 31 < v < 2 ** 31
            vals.append(v)
        lines.append("static const int EQ_GAIN_%s[EQ_GAINS] = {" % name)
        for i in range(0, GAINS, 10):
            lines.append("    " + ", ".join("%d" % v for v in vals[i:i + 10]) + ",")
        lines.append("};")
    with open(os.path.join(here, "eq_tables.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote eq_tables.h: %d steps, g from %.6f to %.4f" % (STEPS, g_of(0), g_of(STEPS - 1)))


if __name__ == "__main__":
    main()
