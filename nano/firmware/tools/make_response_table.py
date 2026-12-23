#!/usr/bin/env python3
"""Write core/response_table.c from Nano's calculated pulse heights.

Usage: python make_response_table.py > ../core/response_table.c     (about a minute)
Needs numpy, miepython and sizedistmerge, like nano/analysis/nano_model.py, which does the work.

The curves are forced to rise with size, which a size table needs. Between 0.45 and 0.9 um the real signal hardly
rises, so sizes in there mean little. That is why there is no class edge between them.
"""
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "analysis"))
import nano_model as nm  # noqa: E402

EDGES = (0.35, 0.45, 0.9, 1.6, 2.5, 4, 6, 10)
AMPLIFIER = 0.949        # share of a 19 us pulse's height that the first amplifier keeps (electronics/analysis/signal_chain.py)
# In the order of particles_t in firmware/core/sizing.h: refractive index, name shown in the results
TABLES = ((nm.PSL, "polystyrene spheres, index 1.59"), (1.50 + 0j, "outdoor air, index 1.50"))

fine = np.geomspace(0.2, 12, 159)
model = nm.Nano()
rise = 1 + 1e-4 * np.arange(len(fine))       # a flat part still needs one size for each height
curves = [(nm.smooth_curve(model, fine, index) * rise)[::2] * AMPLIFIER for index, _ in TABLES]
um = fine[::2]


def number(v):
    text = "%.6g" % v
    return text + "f" if "." in text or "e" in text else text + ".0f"


def rows(values):
    text = [number(v) + "," for v in values]
    return "\n".join("        " + " ".join(text[i:i + 8]) for i in range(0, len(text), 8))


print("/* Made by tools/make_response_table.py from nano/analysis/nano_model.py.")
print(" * Pulse heights in nA for 5 mW from the laser, after the first amplifier.")
print(" * Calculated, not measured. */")
print('#include "sizing.h"\n')
print("const float response_um[RESPONSE_POINTS] = {\n%s\n};" % rows(um))
print('_Static_assert(RESPONSE_POINTS == %d, "RESPONSE_POINTS");\n' % len(um))
print("const response_t response_tables[PARTICLE_KINDS] = {")
for (_, name), na in zip(TABLES, curves):
    printed = [float("%.6g" % v) for v in na]
    assert all(a < b for a, b in zip(printed, printed[1:])), name + " does not always rise"
    print('    {"%s", {\n%s\n    }},' % (name, rows(na)))
print("};")
print("const float bin_edges_um[BINS + 1] = {%s};" % ", ".join("%.2ff" % e for e in EDGES))
