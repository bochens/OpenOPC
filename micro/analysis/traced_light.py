"""OpenOPC Micro: how much of a particle's brightness the drawn mirror brings to the photodiode, and where it lands.

    python traced_light.py [FILE.step]

Mie theory gives how strongly a particle scatters in each direction. Every direction is followed through the parts as
drawn in the STEP file: mirror, block, inlet slot, catch cup, gasket and photodiode. Compared with the simpler shapes
that the shared sizing test uses. The input is checks/sizing/instruments/micro.py.
"""
import sys

import numpy as np

import paths
import micro as M
import scatter as S
import sizing as Z
from rays import Scene

R, CENTRE = 20.0, np.array([0.0, M.RADIUS - M.MIRROR, 0.0])
MIRROR, DIODE = "Curved mirror, 25 mm", "Detector board"
PARTS = [MIRROR, DIODE, "Optics block", "Inlet slot", "Catch cup and fan duct", "Photodiode gasket", "Beam trap", "Mirror lid", "Foam ring behind the mirror"]
HALF = 1.325
scene = Scene(sys.argv[1] if len(sys.argv) > 1 and sys.argv[1].endswith(".step") else paths.STEP, PARTS)


def drawn(d, at, points=False):
    """Share of the light in each direction d that ends on the chip, for a particle at one place."""
    n = len(d)
    p, out, land = np.tile(at, (n, 1)).astype(float), np.zeros(n), np.full((n, 3), np.nan)
    tri, t = scene.hit(p, d)
    part = scene.part_of(tri)

    def chip(q, u):
        return q + ((M.CHIP - q[:, 1]) / np.where(np.abs(u[:, 1]) < 1e-9, 1e-9, u[:, 1]))[:, None] * u

    def on(q):
        return (abs(q[:, 0]) < HALF) & (abs(q[:, 2]) < HALF)

    i = np.where((part == scene.index(DIODE)) & (d[:, 1] > 0))[0]
    q = chip(p[i], d[i])
    out[i[on(q)]] = 1.0                                # straight from the particle
    i = np.where(part == scene.index(MIRROR))[0]
    h = p[i] + t[i, None] * d[i]
    hollow = abs(np.linalg.norm(h - CENTRE, axis=1) - R) < 0.05
    i, h = i[hollow], h[hollow]
    normal = (CENTRE - h) / R                          # smooth ball, not the drawn facets
    r = d[i] - 2 * (d[i] * normal).sum(1)[:, None] * normal
    tri2, _ = scene.hit(h + 5e-3 * normal, r)
    good = (scene.part_of(tri2) == scene.index(DIODE)) & (r[:, 1] > 0)
    q = chip(h, r)
    land[i[good]] = q[good]
    out[i[good & on(q)]] = M.REFLECT
    return (M.WINDOW * out, land) if points else M.WINDOW * out


ins = M.ins
simple = Z.Optics(ins)
ins.detectors = [dict(ins.detectors[0], sees=drawn)]        # from here on, ins has the drawn parts


if __name__ == "__main__":
    real = Z.Optics(ins)
    sizes = np.array([0.3, 0.5, 1, 3, 10, 40])

    def psl(nm):
        return np.array([1.587])

    a, b = simple.table(psl, sizes)[0, :, 0], real.table(psl, sizes)[0, :, 0]
    print("size um   mean nA, drawn parts   dimmest place   brightest   simple shapes   drawn/simple")
    for d, x, y in zip(sizes, b, a):
        print("%7g %14.3f %18.3f %12.3f %12.3f %12.2f" % (d, x.mean() * 1e9, x.min() * 1e9, x.max() * 1e9, y.mean() * 1e9, x.mean() / y.mean()))
    dirs, pts = S.sphere(60000), []
    for at in real.at:
        land = drawn(dirs, at, True)[1]
        pts.append(land[~np.isnan(land[:, 0])])
    P = np.concatenate(pts)
    hit = (abs(P[:, [0, 2]]) < HALF).all(1).mean()
    rad = np.hypot(P[:, 0], P[:, 2])
    print("rays from %d places in the air stream: %.1f%% of what the mirror sends to the photodiode's case lands on the chip" % (len(real.at), 100 * hit))
    print("spot: half of it within %.2f mm of the middle, 90%% within %.2f mm; the chip reaches %.3f mm" % (np.percentile(rad, 50), np.percentile(rad, 90), HALF))
