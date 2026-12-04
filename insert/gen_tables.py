"""Writes fx_lowpass_table.h: the low-pass's coefficients. Run it again after a change; never edit the header.

The filter is the trapezoidal state-variable form (A. Simper): g = tan(pi f / fs), k = 1 / Q, a1 = 1 / (1 + g (g + k)),
a2 = g a1, a3 = g a2, as 32-bit fractions. A pack cannot divide, so they stand in a table by cutoff and resonance.
"""
import math, os
CUT, RES = 97, 11
def f(s): return 60 * 2 ** (s / 11.5)
def q(r): return 0.7071 * (8 / 0.7071) ** (r / 10)
out = ["// Made by gen_tables.py; do not edit by hand.", "enum { LP_CUT = %d, LP_RES = %d };" % (CUT, RES), "static const int LP_TABLE[LP_CUT][LP_RES][3] = {"]
for s in range(CUT):
    row = []
    for r in range(RES):
        g, k = math.tan(math.pi * f(s) / 44100), 1 / q(r)
        a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2
        row.append("{%s}" % ",".join(str(min(2**31 - 1, round(a * 2**31))) for a in (a1, a2, a3)))
    out.append("{" + ",".join(row) + "},")
out += ["};", "static const unsigned short LP_HZ[LP_CUT] = {" + ",".join(str(round(f(s))) for s in range(CUT)) + "};", ""]
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "fx_lowpass_table.h"), "w").write("\n".join(out))
