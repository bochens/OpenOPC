"""OpenOPC Micro: laser light that reaches the photodiode when no particle is in the air.

    python stray_light.py [FILE.step] [--rays 1000000]

Follows laser rays from the last lens through the drawn openings, chamber and beam trap, with bounces off every
drawn surface. Given in nW for 7.4 mW in the air. How much light black printed parts, lenses and glass scatter are
typical published figures, not measured on these parts, so each is also run at a worse value.
"""
import argparse
import math
from multiprocessing import Pool

import numpy as np

import paths
from rays import Scene, lambert, reflect

POWER = 7.4e-3                                         # W
LENS_X = -31.98
Y_LENS, Y_AIR, Z_LENS, WAIST = 1.53, 1.30, 0.53, 13.5e-3    # mm, 1/e2 half-widths at the lens and at the air
MIRROR, DIODE, GLASS = "Curved mirror, 25 mm", "Detector board", "Black glass"
PARTS = [MIRROR, DIODE, GLASS, "Optics block", "Mirror lid", "Foam ring behind the mirror", "Beam trap", "Metal plate in the trap", "Catch cup and fan duct",
         "Inlet slot", "Clean air filter", "Filter cap", "Laser monitor photodiode", "Silicone over the laser monitor", "Photodiode gasket", "Cylindrical lens, 40 mm", "Silicone bead"]
R, CENTRE = 20.0, np.array([0.0, 1.8, 0.0])            # mirror's radius and the middle of its ball
CHIP_Y, HALF = 4.0, 1.325                              # chip plane and half its side, mm
REFLECT, WINDOW = 0.85, 0.94
GLASS_SHINE = 0.0085                                   # at 45 degrees, polarised in the plane of the bounce, n = 1.52
DULL = {"Metal plate in the trap": 0.05, "Foam ring behind the mirror": 0.03, "Photodiode gasket": 0.03, "Clean air filter": 0.6, "Laser monitor photodiode": 0.10, DIODE: 0.10,
        "Cylindrical lens, 40 mm": 0.04, "Silicone over the laser monitor": 0.04, "Silicone bead": 0.04}
CASES = {"typical": {}, "shinier plastic": dict(plastic=0.10), "dusty lens, glass and mirror": dict(lens=5e-3, glass=5e-3, mirror=1e-2),
         "beam 0.4 mm too high": dict(high=0.4), "laser with 2% halo": dict(halo=0.02)}
NORMAL = dict(plastic=0.05, halo=0.002, lens=5e-4, glass=5e-4, mirror=1e-3, high=0.0)
unit = lambda v: v / np.linalg.norm(v, axis=1)[:, None]


def main_beam(n, rng, scale=1.0, high=0.0):
    y, z = rng.normal(0, 0.5, n) * scale, rng.normal(0, Z_LENS / 2 * scale, n)
    zf = rng.normal(0, WAIST / 2 * scale, n)
    o = np.column_stack([np.full(n, LENS_X), y * Y_LENS, z + high])
    return o, unit(np.column_stack([np.full(n, -LENS_X), y * (Y_AIR - Y_LENS), zf - z]))


def lens_scatter(n, rng, high):
    """Strongest near the beam, falling as one over the angle squared."""
    o, d = main_beam(n, rng, 1.0, high)
    a, p = np.exp(rng.uniform(math.log(0.01), math.log(math.pi / 2 * 0.98), n)), rng.uniform(0, 2 * math.pi, n)
    return o, unit(np.column_stack([np.cos(a), np.sin(a) * np.cos(p), np.sin(a) * np.sin(p)]) + (d - [1, 0, 0]))


def follow(s, o, d, w, case, rng, bounces=14):
    refl = np.array([DULL.get(n, case["plastic"]) for n in s.names])
    im, ig, idet = s.index(MIRROR), s.index(GLASS), s.index(DIODE)
    last, by, got = np.full(len(o), -1), np.zeros(len(s.names) + 1), []
    places = []
    for _ in range(bounces):
        if not len(o):
            break
        tri, t = s.hit(o, d)
        k = tri >= 0
        o, d, w, tri, t, last = o[k], d[k], w[k], tri[k], t[k], last[k]
        p = o + t[:, None] * d
        part = s.part[tri]
        q = p + ((CHIP_Y - p[:, 1]) / np.maximum(d[:, 1], 1e-6))[:, None] * d
        on = (part == idet) & (p[:, 1] < 2.81) & (d[:, 1] > 0) & (abs(q[:, 0]) < HALF) & (abs(q[:, 2]) < HALF)
        got.append(w[on] * WINDOW)
        np.add.at(by, last[on], w[on] * WINDOW)
        places.append(np.column_stack([o[on], w[on], last[on]]))
        n = s.normal[tri].copy()
        n[np.sum(n * d, 1) > 0] *= -1
        shine = np.zeros(len(o), bool)
        hollow = (part == im) & (np.linalg.norm(p - CENTRE, axis=1) > R - 0.06)
        shine[hollow] = rng.random(hollow.sum()) > case["mirror"]
        w = w * np.where(hollow, REFLECT, np.where(part == im, 0.04, refl[part]))
        g = np.flatnonzero(part == ig)
        w0 = w[g] / refl[ig]
        spec = rng.random(len(g)) < 0.5
        w[g] = w0 * np.where(spec, 2 * GLASS_SHINE, 2 * case["glass"])
        shine[g] = spec
        m = np.flatnonzero(hollow)                     # exact ball, so flat triangles don't blur the picture
        oc = o[m] - CENTRE
        b = np.sum(oc * d[m], 1)
        p[m] = o[m] + (-b + np.sqrt(np.maximum(b * b - np.sum(oc * oc, 1) + R * R, 0)))[:, None] * d[m]
        n[m] = (CENTRE - p[m]) / R
        d = np.where(shine[:, None], reflect(d, n), lambert(n, rng))
        o = p + np.where(hollow, 0.05, 2e-3)[:, None] * n
        last = np.where(hollow, last, part)
        floor = 1e-7                                   # faint rays are dropped at random, without bias
        faint = w < floor
        live = ~faint | (rng.random(len(w)) < w / floor)
        w = np.where(faint, floor, w)
        o, d, w, last = o[live], d[live], w[live], last[live]
    x = np.concatenate(got)
    return x.sum(), (x**2).sum(), by, np.concatenate(places)


def job(a):
    path, name, seed, n = a
    case, rng, s, out = {**NORMAL, **CASES[name]}, np.random.default_rng(seed), Scene(path, PARTS), {}
    for src, share in (("main beam", 1 - case["halo"]), ("halo", case["halo"]), ("lens scatter", case["lens"])):
        o, d = main_beam(n, rng, 1.0, case["high"]) if src == "main beam" else main_beam(n, rng, 4.0, case["high"]) if src == "halo" else lens_scatter(n, rng, case["high"])
        k = POWER * 1e9 * share / n
        x, y, by, pl = follow(s, o, d, np.ones(n), case, rng)
        pl[:, 3] *= k
        out[src] = (x * k, y * k * k, by * k, pl)
    return name, out, s.names


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step", nargs="?", default=paths.STEP)
    ap.add_argument("--rays", type=int, default=1_000_000)
    ap.add_argument("--places", action="store_true", help="list where the light comes from")
    a = ap.parse_args()
    seeds = 2
    with Pool(4) as p:
        rows = p.map(job, [(a.step, c, s, a.rays) for c in CASES for s in range(seeds)], chunksize=1)
    print("Stray light on the photodiode, nW, and what it bounced off last (mirror not counted)")
    for c in CASES:
        mine = [r for r in rows if r[0] == c]
        names, total, var, by, text = mine[0][2] + ["straight from the lens"], 0, 0, 0, []
        for src in mine[0][1]:
            x = np.array([[r[1][src][0], r[1][src][1]] for r in mine])
            total, var, by = total + x[:, 0].mean(), var + x[:, 1].sum() / seeds**2, by + np.mean([r[1][src][2] for r in mine], 0)
            text.append(f"{src} {x[:, 0].mean():.2f}")
        top = sorted(zip(by, names), reverse=True)[:4]
        print(f"  {c:30s} {total:8.2f} +/- {math.sqrt(var):.2f}   " + ", ".join(text) + "\n      " + ", ".join(f"{n} {100 * v / max(total, 1e-12):.0f}%" for v, n in top))
        if a.places:
            q = np.vstack([r[1][src][3] for r in mine for src in r[1]])
            key = np.round(q[:, :3] / 2) * 2
            u, i = np.unique(np.column_stack([key, q[:, 4]]), axis=0, return_inverse=True)
            v = np.bincount(i.ravel(), q[:, 3]) / seeds
            for j in np.argsort(-v)[:6]:
                print("          from near", u[j, :3], names[int(u[j, 3])], f"{v[j]:.2f} nW")
