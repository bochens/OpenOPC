"""OpenOPC Light: where a particle's light lands on the photodiode's chip.

    python light_image.py [FILE.step]

Light from 24 places in the air jet goes by the drawn mirror to the plane of the chip. Rays that a drawn part stops on
the way are lost. Then the photodiode is taken to be out of place, and the light that still lands on its chip is added up.
"""
import pathlib
import sys

import numpy as np

from light_signal import CHIP, CLEAR, DIODE, MIRROR, PSL, R, SKIN, Optics, jet, phase
from rays import reflect, sphere_points

STEP = pathlib.Path(__file__).resolve().parent.parent / "light/cad/openopc_light.step"


def landing(opt, src, d):
    """Where rays from src along d cross the chip's plane by way of the mirror (x, z), and which rays get there."""
    s, o = opt.scene, np.tile(src, (len(d), 1)).astype(float)
    m = np.flatnonzero(s.part_of(s.hit(o, d)[0]) == s.index(MIRROR))
    oc = o[m] - opt.centre
    b = (oc * d[m]).sum(1)
    p = o[m] + (-b + np.sqrt(b * b - (oc * oc).sum(1) + R * R))[:, None] * d[m]
    n = (opt.centre - p) / R
    m, p, n = (q[np.hypot(p[:, 0], p[:, 2]) < CLEAR] for q in (m, p, n))
    r = reflect(d[m], n)
    q = p + (((opt.surface_y - p[:, 1]) / r[:, 1])[:, None] * r)
    tri, far = s.hit(p + SKIN * n, r)
    free = far > np.linalg.norm(q - p, axis=1) - 0.2            # nothing before the plane
    return m, q[:, [0, 2]], free


if __name__ == "__main__":
    opt = Optics(sys.argv[1] if len(sys.argv) > 1 else str(STEP))
    d, pts = sphere_points(60000), jet()
    print(f"{len(pts)} places in the jet, chip {2 * CHIP:.2f} mm square, chip at y = {opt.surface_y:.2f} mm")
    for um in (0.2, 0.3, 1.0, 3.0):
        f, at, w, ok = phase(um, PSL, d), [], [], []
        for p in pts:
            m, q, free = landing(opt, p, d)
            at.append(q), w.append(f[m]), ok.append(free)
        at, w, ok = np.vstack(at), np.concatenate(w), np.concatenate(ok)
        free, at, w = w[ok].sum() / w.sum(), at[ok], w[ok]
        middle = np.average(at, axis=0, weights=w)

        def on(dx=0.0, dz=0.0):
            return 100 * w[(abs(at[:, 0] - dx) < CHIP) & (abs(at[:, 1] - dz) < CHIP)].sum() / w.sum()

        def within(share):
            i = np.argsort(e := abs(at).max(1))
            return e[i][np.searchsorted(np.cumsum(w[i]), share * w.sum())]

        print(f"{um:4.1f} um: {100 * free:5.1f}% of the mirror's light has a free way, {on():5.1f}% of that lands on the chip; middle at "
              f"{middle[0]:+.2f} along the laser, {middle[1]:+.2f} up; half within {within(.5):.2f} mm, 90% within {within(.9):.2f}, 95% within {within(.95):.2f}")
        print("         photodiode out of place, along the laser: " + ", ".join(f"{x} mm {min(on(dx=x), on(dx=-x)):.0f}%" for x in (0.2, 0.3, 0.5)) +
              "; up or down: " + ", ".join(f"{x} mm {min(on(dz=x), on(dz=-x)):.0f}%" for x in (0.2, 0.3, 0.5)))
