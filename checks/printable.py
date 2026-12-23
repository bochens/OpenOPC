"""Can the printed parts be printed? Closed solids, thin walls and unsupported overhangs.

    python printable.py FILE.step --part "Optics block" --up 1 0 0 [--least 0.8] [--angle 45]

Wall thickness is measured straight inward from points spread over the surface. An overhang is
a downward face steeper than the angle, more than 0.3 mm above the bed. Bridges are not told
apart from overhangs, so look at the size and place of each patch.
"""
import argparse

import numpy as np

from rays import Scene
from solid import manifolds


def check(path, part, up, least=0.8, angle=45.0, n=60000, tol=0.02):
    parts, bad = manifolds(path, tol)
    m = parts[part]
    s = Scene(path, [part], tol)
    rng = np.random.default_rng(1)
    k = rng.choice(len(s.area), n, p=s.area / s.area.sum())
    a, b = np.sqrt(rng.random(n)), rng.random(n)
    tri = s.v[s.t[k]]
    p = (1 - a)[:, None] * tri[:, 0] + (a * (1 - b))[:, None] * tri[:, 1] + (a * b)[:, None] * tri[:, 2]
    nrm = s.normal[k]
    hit, t = s.hit(p - 2e-3 * nrm, -nrm)
    # only a wall if the far side faces away
    wall = (hit >= 0) & (np.sum(s.normal[hit] * -nrm, 1) > 0.5)
    thin = wall & (t < least)
    # Ribs between engraved letters are thin but only as tall as the letters are deep. Leave out what stands less
    # than 1 mm high on one of the part's six outer faces. A thin wall is taller, so the rest of it still counts.
    low, high = s.v.min(0), s.v.max(0)
    side = np.abs(nrm) < 0.1
    letter = thin & (side & ((p - low < 1) | (high - p < 1))).any(1)
    thin &= ~letter
    up = np.asarray(up, float) / np.linalg.norm(up)
    h = p @ up
    steep = (nrm @ up < -np.sin(np.radians(90 - angle)) - 1e-6) & (h > h.min() + 0.3)
    area = s.area.sum()
    return dict(closed=part not in [b[0] for b in bad], pieces=len(m.decompose()), volume=m.volume(),
                thinnest=t[wall].min(), thin=thin.sum() / n * area, letters=letter.sum() / n * area, thin_at=patches(p[thin], area / n),
                hang=steep.sum() / n * area, hang_at=patches(p[steep], area / n))


def patches(p, unit, cell=8.0):
    """Biggest groups of points within 8 mm cubes, as (area mm2, centre)."""
    if not len(p):
        return []
    key = np.floor(p / cell).astype(int)
    u, inv, c = np.unique(key, axis=0, return_inverse=True, return_counts=True)
    order = np.argsort(-c)[:4]
    return [(round(float(c[i] * unit), 1), tuple(np.round(p[inv.reshape(-1) == i].mean(0), 1).tolist())) for i in order]


def report(path, part, up, least, angle):
    r = check(path, part, up, least, angle)
    print(f"{part}: {'closed' if r['closed'] else 'NOT CLOSED'}, {r['pieces']} piece(s), {r['volume'] / 1000:.1f} cm3")
    print(f"   thinnest wall {r['thinnest']:.2f} mm; {r['thin']:.0f} mm2 under {least} mm {r['thin_at'] if r['thin'] else ''}")
    print(f"   overhang past {angle:.0f} deg: {r['hang']:.0f} mm2 {r['hang_at'] if r['hang'] else ''}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step")
    ap.add_argument("--part", required=True)
    ap.add_argument("--up", nargs=3, type=float, required=True)
    ap.add_argument("--least", type=float, default=0.8)
    ap.add_argument("--angle", type=float, default=45)
    o = ap.parse_args()
    report(o.step, o.part, o.up, o.least, o.angle)
