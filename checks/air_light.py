"""OpenOPC Light: pressure through the air path, from the drawn bores.

    python air_light.py [FILE.step]

Bore sizes are read off the parts by cutting them, so a changed drawing changes the answer. Soft tubes are
entered by hand, with rounded lengths. Laminar
friction plus 1.5 velocity heads at every step in bore. Filters and pump: the makers' figures,
taken as straight lines.
"""
import math
import sys

import numpy as np

from solid import manifolds

MU, RHO = 1.81e-5, 1.2
STEP = sys.argv[1] if len(sys.argv) > 1 else "../light/cad/openopc_light.step"
FILTER = 10.3e3 / 141.6e-6                # Pa s/m3, DIF-MN50: 0.3 SCFM at 1.5 psi
FREE, STALL = 2.0e-3 / 60, 6000.0         # pump: m3/s with no load, Pa at no flow


def bore(m, axis, at, mid):
    """Diameter of the hole round `mid` when the part is cut across `axis` at `at`."""
    turn = {"x": [[0, 1, 0, 0], [0, 0, 1, 0], [1, 0, 0, 0]], "z": np.eye(4)[:3]}[axis]
    holes = m.transform(np.array(turn, float)).slice(at).to_polygons()
    best = None
    for p in holes:
        p = np.asarray(p)
        x, y = p[:, 0], p[:, 1]
        area = 0.5 * np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y)
        near = np.hypot(x - mid[0], y - mid[1]).max()
        if area < 0 and (best is None or near < best[0]):
            best = (near, 2 * math.sqrt(-area / math.pi))
    return best[1] if best else float("nan")


def drop(q, d_mm, l_mm, k=1.5):
    d, l = d_mm * 1e-3, l_mm * 1e-3
    v = q / (math.pi / 4 * d * d)
    return 128 * MU * l * q / (math.pi * d**4) + k * RHO * v * v / 2


if __name__ == "__main__":
    p, _ = manifolds(STEP)
    noz, out, tube, man, coil = (p[n] for n in ("Inlet nozzle", "Outlet elbow", "Sample tube, 1/8 inch steel", "Air manifold", next(n for n in p if n.startswith("Flow tube") and "hose" not in n)))
    s, c = 1e-6, 2e-6                     # sample and clean air, m3/s
    b_tube, b_tip = bore(tube, "z", 45, (0, 0)), bore(noz, "z", 5, (0, 0))
    b_out = [bore(out, "z", -10, (0, 0)), bore(out, "z", -25, (0, 0)), bore(out, "x", -15, (0, -30))]
    print(f"drawn bores, mm: inlet {b_tube:.2f}, jet tip {b_tip:.2f}, outlet {b_out[0]:.2f} / {b_out[1]:.2f} / {b_out[2]:.2f}")
    v = (s + c) / (math.pi / 4 * (b_tip * 1e-3)**2)
    re = RHO * v * b_tip * 1e-3 / MU
    print(f"jet at the tip {v:.2f} m/s, Reynolds number {re:.0f} (smooth flow needs under about 2000)")
    print(f"sample core inside it {b_tip * math.sqrt(s / (s + c)):.2f} mm wide if speeds are even, about {b_tip * math.sqrt(1 - math.sqrt(1 - s / (s + c))):.2f} mm in a settled (parabolic) flow")
    inlet = drop(s, b_tube, 40) + drop(s + c, b_tip, 10)
    outlet = drop(s + c, b_out[0], 18) + drop(s + c, b_out[1], 10) + drop(s + c, b_out[2], 20)
    hoses = {"outlet to filter (90 mm, 4.8 bore)": drop(s + c, 4.8, 90), "filter to manifold (170 mm, 4.8)": drop(s + c, 4.8, 170),
             "manifold to filter (75 mm, 4.8)": drop(s + c, 4.8, 75), "filter to manifold (190 mm, 4.8)": drop(s + c, 4.8, 190)}
    bends = 4 * drop(s + c, 2.8, 20)
    filt = 2 * FILTER * (s + c)
    flow = 128 * MU * 0.6 * s / (math.pi * (1.6e-3)**4)
    total = inlet + outlet + sum(hoses.values()) + bends + filt + flow
    for n, x in {"inlet and jet": inlet, "outlet": outlet, **hoses, "manifold channels": bends, "two filters, clean": filt, "flow tube": flow}.items():
        print(f"  {n:38s} {x:6.1f} Pa")
    leak = STALL / FREE
    need = (s + c) + total / leak
    print(f"pump works against {total / 100:.1f} mbar (limit 25 for long running) at {100 * need / FREE:.0f}% of full speed")
    for clog in (3, 6, 10):
        t = total + (clog - 1) * filt
        print(f"  filters {clog} times as tight: {t / 100:.0f} mbar, {100 * ((s + c) + t / leak) / FREE:.0f}% speed")
    print(f"flow sensor sees {flow:.0f} Pa of its 125 Pa range at 1 cm3/s; full scale at {125 / flow:.2f} cm3/s")
    print(f"a flow tube bore of 1.5 or 1.7 mm (maker's tolerance) reads {100 * ((1.6 / 1.5)**4 - 1):+.0f}% or {100 * ((1.6 / 1.7)**4 - 1):+.0f}% until calibrated")
