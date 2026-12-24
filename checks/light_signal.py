"""OpenOPC Light: how much of a particle's light reaches the photodiode past the drawn parts.

    python light_signal.py [FILE.step]

Particle light is Mie scattering (miepython) for a laser along +X, polarised along Z. Rays
bounce off the drawn mirror position and are stopped by any drawn part. Then every optical
part is misplaced at random and the loss is counted. Written apart from light/analysis, to
check it.
"""
import math
import sys

import miepython as mie
import numpy as np

from rays import Scene, reflect, sphere_points, turn

LAM = 0.658                       # um
PSL = 1.59 + 0j
MIRROR, DIODE = "Concave mirror, 25 mm", "Photodiode"
PARTS = [MIRROR, DIODE, "Detector board", "Optics block", "Mirror cell", "Inlet nozzle", "Sample tube, 1/8 inch steel", "Outlet elbow",
         "Lens tube", "Beam trap", "Black glass"]
R = 20.0                          # mirror radius, Edmund 43-464
CLEAR = 11.25                     # its good area ends here
SKIN = 0.05                       # mm, start this far off the mirror, to clear its flat triangles
CHIP = 1.325                      # half side of the BPW34's 7.0 to 7.5 mm2 chip (2.65 x 2.65)
REFLECT = 0.85                    # protected aluminium, 400-700 nm average from the maker
AMP_PER_W = 0.40                  # BPW34 at 658 nm, read off its data sheet curve
POWER = 0.054                     # W at the jet, from 130 mA
WIDE, WAIST = 1.04, 18.4e-3       # mm, 1/e2 half-widths along Y and Z


def phase(d_um, index, dirs, n=6001):
    """Scattered power per steradian for 1 W/um2 on the particle, um2/sr."""
    mu = np.linspace(-1, 1, n)
    pm = mie.phase_matrix(index, math.pi * d_um / LAM, mu, norm="qsca")
    side = np.maximum(1 - dirs[:, 0]**2, 1e-12)
    c2 = (dirs[:, 2]**2 - dirs[:, 1]**2) / side
    return math.pi * d_um**2 / 4 * (np.interp(dirs[:, 0], mu, pm[0, 0]) + np.interp(dirs[:, 0], mu, pm[0, 1]) * c2)


class Optics:
    def __init__(self, path, parts=PARTS):
        self.scene = Scene(path, parts)
        v = self.scene.home[MIRROR][0]
        self.vertex = np.array([0.0, v[np.hypot(v[:, 0], v[:, 2]) < 0.6][:, 1].min(), 0.0])
        front = self.scene.home[DIODE][0][:, 1].max()                    # the chip lies a little behind the front of its case
        self.surface_y = front + 1 - self.scene.hit(np.array([[0, front + 1, 0]]), np.array([[0, -1.0, 0]]))[1][0]
        self.set()

    def set(self, moves=None):
        if moves and MIRROR in moves:          # the mirror is glued into its cell
            moves = {**moves, "Mirror cell": moves[MIRROR]}
        self.scene.place(moves)
        r, p, s = (moves or {}).get(MIRROR, (np.eye(3), np.zeros(3), np.zeros(3)))
        self.centre = r @ (self.vertex - [0, R, 0] - p) + p + s
        self.axis = r @ np.array([0.0, 1, 0])
        self.chip = (moves or {}).get(DIODE, (None, None, np.zeros(3)))[2] + [0, self.surface_y, 0]

    def to_chip(self, src, d):
        """For rays from src along d: 1 where the ray reaches the chip, and how (1 direct, 2 mirror)."""
        way = np.zeros(len(d), int)
        s = self.scene
        o = np.broadcast_to(src, d.shape).astype(float)
        tri, t = s.hit(o, d)
        part = s.part_of(tri)
        q = o + t[:, None] * d
        way[(part == s.index(DIODE)) & self._on_chip(q)] = 1
        m = np.flatnonzero(part == s.index(MIRROR))
        oc = o[m] - self.centre
        b = np.sum(oc * d[m], 1)
        p = o[m] + (-b + np.sqrt(b * b - np.sum(oc * oc, 1) + R * R))[:, None] * d[m]
        n = (self.centre - p) / R
        rel = p - self.centre
        good = np.linalg.norm(rel - (rel @ self.axis)[:, None] * self.axis, axis=1) < CLEAR
        r = reflect(d[m], n)
        tri, t = s.hit(p + SKIN * n, r)
        q = p + SKIN * n + t[:, None] * r
        way[m[good & (s.part_of(tri) == s.index(DIODE)) & self._on_chip(q)]] = 2
        return way

    def _on_chip(self, q):
        e = q - self.chip
        return (abs(e[:, 1]) < 0.02) & (abs(e[:, 0]) < CHIP) & (abs(e[:, 2]) < CHIP)


def jet(radius=0.4, shift=(0, 0, 0)):
    pts = [(r * math.cos(a), r * math.sin(a), 0.0) for k in range(4)
           for r in [radius * math.sqrt((k + 0.5) / 4)] for a in np.arange(6) * math.pi / 3 + 0.5 * k]
    return np.array(pts) + shift


def beam(p):
    """Laser brightness at points in the jet, W/um2."""
    peak = 2 * POWER / (math.pi * WIDE * WAIST) * 1e-6
    rayleigh = math.pi * (WAIST * 1e3)**2 / LAM * 1e-3
    return peak * np.exp(-2 * (p[:, 1] / WIDE)**2) / np.sqrt(1 + (p[:, 0] / rayleigh)**2)


def signal(opt, sizes, index=PSL, n=40000, shift=(0, 0, 0)):
    """Pulse height in nA, [size][place in the jet], and the share arriving without the mirror."""
    d = sphere_points(n)
    f = np.array([phase(s, index, d) for s in sizes])
    pts = jet(shift=shift)
    out, straight = np.zeros((len(sizes), len(pts))), np.zeros(len(sizes))
    for j, (p, e) in enumerate(zip(pts, beam(pts))):
        way = opt.to_chip(p, d)
        for w, eff in ((1, 1.0), (2, REFLECT)):
            x = f[:, way == w].sum(1) * 4 * math.pi / n * e * eff * AMP_PER_W * 1e9
            out[:, j] += x
            if w == 1:
                straight += x / len(pts)
    return out, straight / out.mean(1)


if __name__ == "__main__":
    path = sys.argv[1] if len(sys.argv) > 1 else "../light/cad/openopc_light.step"
    opt = Optics(path)
    print(f"drawn mirror vertex {opt.vertex[1]:.2f} mm from the jet, diode surface {opt.surface_y:.2f} mm")
    sizes = [0.3, 0.5, 1.0, 3.0, 10.0]
    s, direct = signal(opt, sizes)
    # the parts that stand in the light, taken away one kind at a time
    print("\nPulse height, nA: average, lowest place in the jet, share that skips the mirror")
    for d, row, q in zip(sizes, s, direct):
        print(f"  {d:5.1f} um {row.mean():9.2f} {row.min():9.2f} {100 * q:5.1f}%")
    base = signal(opt, [0.3, 1.0], n=16000)[0].mean(1)
    print("\nOne part out of place: share of the 0.3 um and 1 um signal left")
    eye, at = np.eye(3), lambda v: (np.eye(3), np.zeros(3), np.array(v, float))
    v = opt.vertex
    tests = {}
    for mm in (0.1, 0.2, 0.3, 0.5):
        tests[f"mirror {mm} mm along the laser"] = {MIRROR: at([mm, 0, 0])}
        tests[f"mirror {mm} mm up"] = {MIRROR: at([0, 0, mm])}
        tests[f"mirror {mm} mm nearer"] = {MIRROR: at([0, -mm, 0])}
    for deg in (0.5, 1.0, 2.0):
        tests[f"mirror cell tilted {deg} deg"] = {MIRROR: (turn([1, 0, 0], math.radians(deg)), v, np.zeros(3))}
    tests["photodiode 0.3 mm along the laser"] = {DIODE: at([0.3, 0, 0])}
    tests["photodiode surface 0.7 mm deeper"] = {DIODE: at([0, -0.7, 0])}
    for k, mv in tests.items():
        opt.set(mv)
        x = signal(opt, [0.3, 1.0], n=16000)[0].mean(1) / base
        print(f"  {k:38s} {100 * x[0]:4.0f}% {100 * x[1]:4.0f}%")
    opt.set()
    print("\nEverything out of place at once, 200 random builds, share of the 0.3 um signal")
    rng = np.random.default_rng(1)
    for label, mirror, other in (("as printed, 0.25 mm", 0.25, 0.25), ("mirror set by its screws, 0.1 mm", 0.10, 0.15)):
        got = []
        for _ in range(200):
            g = lambda s: rng.normal(0, s, 3)
            opt.set({MIRROR: at(g(mirror)), DIODE: at(g(other)), "Inlet nozzle": at(g(other / 2)), "Outlet elbow": at(g(other / 2))})
            shift = g(other) * [1, 1, 0]
            got.append(signal(opt, [0.3], n=3000, shift=shift)[0].mean() / base[0])
        a, b, c = np.percentile(got, [5, 50, 95])
        print(f"  {label:34s} middle {100 * b:.0f}%, worst 1 in 20 {100 * a:.0f}%")
