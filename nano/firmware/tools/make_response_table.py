#!/usr/bin/env python3
"""Write core/response_table.c from Nano's calculated pulse heights.

Usage: python make_response_table.py > ../core/response_table.c     (about a minute)
Needs numpy, miepython and sizedistmerge, like nano/analysis/nano_model.py, which does the work.

The curves are forced to rise with size, which a size table needs. Between 0.45 and 0.9 um the real signal hardly
rises, so sizes in there mean little. That is why there is no class edge between them.

Large particles overshoot in the jet and cross the light faster than the air. Their pulses are shorter, and the
amplifier keeps less of a short pulse, so that is part of the curves too.
"""
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "analysis"))
import nano_model as nm  # noqa: E402

EDGES = (0.35, 1, 2.5, 5, 10)
# Share of a pulse's height that the first amplifier keeps, against the particle's speed in m/s (tests/chain_test.py)
KEPT = ([0.7, 0.9, 1.1, 1.3, 1.5, 1.7, 1.9], [0.995, 0.973, 0.949, 0.923, 0.895, 0.867, 0.839])
FASTER = ([1, 2.5, 5, 10], [1, 1.04, 1.17, 1.54])    # than the air, against aerodynamic size in um (3D flow model)
# In the order of particles_t in firmware/core/sizing.h: refractive index, density in g/cm3, name shown in the results
TABLES = ((nm.PSL, 1.05, "polystyrene spheres, index 1.59"), (1.50 + 0j, 1.65, "outdoor air, index 1.50"))


class Amplified(nm.Nano):
    """The optics, and what the amplifier keeps of the signal of a particle with this density"""
    density = 1

    def signal(self, d, index):
        speed = self.speed * np.interp(d * np.sqrt(self.density), *FASTER)
        return super().signal(d, index) * np.interp(speed, *KEPT)


def curve(index, density):
    model.density = density
    return nm.smooth_curve(model, fine, index)


fine = np.geomspace(0.2, 18, 159)
model = Amplified()
rise = 1 + 1e-4 * np.arange(len(fine))       # a flat part still needs one size for each height
curves = [(curve(index, density) * rise)[::2] for index, density, _ in TABLES]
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
for (_, _, name), na in zip(TABLES, curves):
    printed = [float("%.6g" % v) for v in na]
    assert all(a < b for a, b in zip(printed, printed[1:])), name + " does not always rise"
    print('    {"%s", {\n%s\n    }},' % (name, rows(na)))
print("};")
print("const float bin_edges_um[BINS + 1] = {%s};" % ", ".join("%.2ff" % e for e in EDGES))
