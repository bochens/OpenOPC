#!/usr/bin/env python3
"""Write core/response_table.c: how high a scatter signal is for each particle size. Calculated, not measured.

The light comes from the same model as the sizing test of all instruments (checks/sizing), so both always agree. A perfect
ball has very sharp peaks in its light, only 1% wide in size. Real particles don't show them one by one, so each point of
the table is the average over a small range of sizes.

Needs numpy and scipy.  Run: python tools/make_response_table.py > core/response_table.c   (about a minute)
"""
import pathlib
import sys

import numpy as np

SIZING = pathlib.Path(__file__).resolve().parents[3] / "checks/sizing"
sys.path[:0] = [str(SIZING), str(SIZING / "instruments")]
import common  # noqa: E402
import micro  # noqa: E402
import sizing  # noqa: E402

# Balls of about 0.41 to 0.54 um all give the same light, so no edge can lie there.
EDGES = (0.30, 0.35, 0.40, 0.60, 0.72, 0.86, 1.0, 1.25, 1.5, 1.8, 2.2, 2.5, 3.0,
         3.7, 4.5, 5.5, 6.6, 8.0, 10, 12.5, 16, 20, 28, 40)
SIZES = np.geomspace(0.15, 45, 90)
EACH = 24                                              # sizes averaged for one point
# In the order of particles_t in firmware/core/sizing.h
TABLES = (("calibration spheres", "polystyrene spheres, index 1.58"), ("outdoor", "outdoor air, index 1.50"))
# Share of particles that reach the light, from the airflow calculation in
# still air: size in um, one over that share
INLET = ((1, 1.0), (1.2, 1.04), (5, 1.04), (15, 1.0), (20, 1.0), (30, 1.1), (40, 1.5))


def heights(kind):
    """nA for each of SIZES, always rising"""
    step = SIZES[1] / SIZES[0]
    fine = (SIZES[:, None] * step ** ((np.arange(EACH) + 0.5) / EACH - 0.5)).ravel()
    optics = sizing.Optics(micro.ins)
    na = optics.table(common.PARTICLES[kind], fine)[0][:, 0].mean(1) * 1e9
    y = np.log(na).reshape(-1, EACH).mean(1)
    return np.exp(sizing.rising(y) + 1e-4 * np.arange(len(y)))


def lines(values, form):
    for i in range(0, len(values), 8):
        yield "    " + " ".join(form % v + "f," for v in values[i:i + 8])


def main():
    power = [v for what, v, *_ in micro.ins.inputs if what == "laser power at the air"][0]
    print("/* Made by tools/make_response_table.py from the model in checks/sizing.")
    print(" * Heights of the scatter signals in nA with %.1f mW of laser light at the air (8.5 mW" % (power * 1e3))
    print(" * from the diode). Calculated, not measured. */")
    print('#include "sizing.h"\n#include "air.h"\n')
    print("const float response_um[RESPONSE_POINTS] = {")
    print("\n".join(lines(SIZES, "%.4f")))
    print("};")
    print('_Static_assert(RESPONSE_POINTS == %d, "RESPONSE_POINTS");\n' % len(SIZES))
    print("const response_t response_tables[PARTICLE_KINDS] = {")
    for kind, name in TABLES:
        na = heights(kind)
        text = ["%.6g" % v for v in na]
        assert all(float(a) < float(b) for a, b in zip(text, text[1:])), kind
        print('    {"%s", {' % name)
        print("\n".join("    " + s for s in lines(na, "%#.6g")))
        print("    }},")
    print("};")
    print("const float bin_edges_um[BINS + 1] = {")
    print("\n".join(lines(EDGES, "%.2f")))
    print("};")
    print("/* Particles that stick in the inlet: counts of each class are multiplied by this. */")
    print("const float inlet_factor[BINS] = {")
    size, factor = zip(*INLET)
    middle = [(a * b)**0.5 for a, b in zip(EDGES, EDGES[1:])]
    print("\n".join(lines(np.interp(middle, size, factor), "%.3f")))
    print("};")


if __name__ == "__main__":
    main()
