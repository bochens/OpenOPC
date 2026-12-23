#!/usr/bin/env python3
"""How much mirror light the air nozzles block, and how much the layout forgives misalignment.

Traces rays from the jet to the mirror and on to the photodiode, with the same axes as
feasibility.py: laser along +x, air jet along y, mirror at -z, photodiode at +z. The
laser is polarised along the jet, so small particles send little light toward the nozzles.
They are weighted by that dipole pattern. "Even" counts every direction equally, which is a
pessimistic limit. Neither is a full Mie calculation, so only numpy is needed.
"""
import numpy as np

FOCUS_R = 20.0              # mm, mirror radius of curvature, Edmund 43-464
CLEAR_RADIUS = 11.25        # mm, 90% clear aperture of a 25 mm mirror
JET_RADIUS = 0.4            # mm
# (side, distance from beam, radius) steps as in light/cad: +1 is the inlet above the beam, -1 the outlet.
NOZZLES = [(1, 2.5, 1.35), (1, 13.5, 5.0), (-1, 2.5, 1.7), (-1, 13.5, 5.0)]


def blocked(start, end, nozzles, steps=160):
    """True for each straight path from start to end that passes through a nozzle."""
    hit = np.zeros(len(start), bool)
    for k in np.linspace(0, 1, steps):
        q = start + k * (end - start)
        along, radius = q[:, 1], np.hypot(q[:, 0], q[:, 2])
        for way, begin, r in nozzles:
            hit |= (way * along >= begin) & (radius <= r)
    return hit


def share(vertex=14.3, detector=17.0, half=1.325, side=0.0, nozzles=NOZZLES, even=False,
          n=60_000, throat=(), up=0.0):
    """Percent of the clear mirror's light that reaches the photodiode.

    throat lists (distance from jet, radius) of round openings on the way to the photodiode.
    side moves the mirror along the laser axis and up along the jet, with the jet and photodiode fixed.
    """
    rng = np.random.default_rng(1)
    dirs = rng.normal(size=(n, 3))
    dirs /= np.linalg.norm(dirs, axis=1)[:, None]
    radius, angle = JET_RADIUS * np.sqrt(rng.random(n)), 2 * np.pi * rng.random(n)
    src = np.column_stack([radius * np.cos(angle), np.zeros(n), radius * np.sin(angle)])
    shift = np.array([side, up, 0])
    centre = np.array([side, up, FOCUS_R - vertex])
    oc = src - centre
    b = np.sum(oc * dirs, 1)
    t = -b + np.sqrt(b**2 - np.sum(oc**2, 1) + FOCUS_R**2)
    p = src + t[:, None] * dirs
    on = (p[:, 2] < centre[2]) & (np.hypot(*(p - shift)[:, :2].T) < CLEAR_RADIUS)
    normal = (centre - p) / FOCUS_R
    r = dirs - 2 * np.sum(dirs * normal, 1)[:, None] * normal
    q = p + ((detector - p[:, 2]) / r[:, 2])[:, None] * r
    hit = on & (r[:, 2] > 0) & (abs(q[:, 0]) < half) & (abs(q[:, 1]) < half)
    hit &= ~blocked(src, p, nozzles) & ~blocked(p, q, nozzles)
    for y, limit in throat:
        x = p + ((y - p[:, 2]) / r[:, 2])[:, None] * r
        hit &= np.hypot(x[:, 0], x[:, 1]) < limit
    weight = np.ones(n) if even else 1 - dirs[:, 1]**2
    return 100 * weight[hit].sum() / weight[on].sum()


if __name__ == "__main__":
    print("Share of clear-mirror light on the photodiode, 0.8 mm jet")
    print("No nozzles, BPW34 at 17 mm: %.0f%%" % share(nozzles=[]))
    print("%-7s %8s %8s %12s %12s" % ("diode", "distance", "aligned", "0.3 mm side", "0.5 mm near") + "   aligned, even")
    for name, half in (("BPW34", 1.325), ("FDS100", 1.8)):
        for d in (15, 16, 17, 18):
            print("%-7s %8d %7.0f%% %11.0f%% %11.0f%% %14.0f%%" % (name, d, share(detector=d, half=half),
                  share(detector=d, half=half, side=0.3), share(vertex=13.8, detector=d, half=half),
                  share(detector=d, half=half, even=True)))
