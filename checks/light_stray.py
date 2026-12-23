"""OpenOPC Light: laser light that reaches the photodiode with no particle in the air.

    python light_stray.py [FILE.step] [--rays 1500000]

Follows laser rays from the lens through the drawn slits, chamber and beam trap, with
bounces off every drawn surface. Reported in uW for 54 mW at the jet. How shiny black
printed parts are, and how much light a lens or glass surface scatters, are typical
published figures, not measured on these parts, so each is also run at a worse value.
"""
import argparse
import math
from multiprocessing import Pool

import numpy as np

from light_signal import CHIP, DIODE, MIRROR, PARTS, POWER, R, REFLECT, SKIN, Optics
from rays import lambert, reflect

LENS_X = -49.0
W_Y, W_Z, WAIST = 1.04, 0.55, 18.4e-3       # mm, beam half-widths at the lens and at the jet
STRAY_PARTS = PARTS + ["Metal strip in the trap", "Laser monitor photodiode", "Mirror seal"]
# share of light that bounces off, spread evenly over all directions
DULL = {"Metal strip in the trap": 0.05, "Mirror seal": 0.03, "Laser monitor photodiode": 0.10,
        "Sample tube, 1/8 inch steel": 0.5, DIODE: 0.10}
GLASS = "Black glass"
GLASS_SHINE = 0.0085                        # 45 degrees, polarised in the plane of the bounce, n = 1.52
CASES = {
    "typical": dict(plastic=0.05, halo=0.002, lens=5e-4, glass=5e-4, mirror=1e-3),
    "shinier plastic": dict(plastic=0.10, halo=0.002, lens=5e-4, glass=5e-4, mirror=1e-3),
    "dusty lens and glass": dict(plastic=0.05, halo=0.002, lens=5e-3, glass=5e-3, mirror=1e-2),
    "beam 0.6 mm too high": dict(plastic=0.05, halo=0.002, lens=5e-4, glass=5e-4, mirror=1e-3, high=0.6),
    "laser with 2% halo": dict(plastic=0.05, halo=0.02, lens=5e-4, glass=5e-4, mirror=1e-3),
}


def unit(v):
    return v / np.linalg.norm(v, axis=1)[:, None]


def main_beam(n, rng, scale=1.0, high=0.0):
    """Rays of the converging sheet. scale > 1 makes the wide, faint skirt round a real laser beam."""
    y, z = rng.normal(0, W_Y / 2 * scale, n), rng.normal(0, W_Z / 2 * scale, n) + high
    zf = rng.normal(0, WAIST / 2 * scale, n) + high
    o = np.column_stack([np.full(n, LENS_X), y, z])
    return o, unit(np.column_stack([np.full(n, -LENS_X), np.zeros(n), zf - z]))


def lens_scatter(n, rng):
    """Light scattered by the lens: strongest near the beam, falling as one over angle squared."""
    o, d = main_beam(n, rng)
    a = np.exp(rng.uniform(math.log(0.01), math.log(math.pi / 2 * 0.98), n))
    p = rng.uniform(0, 2 * math.pi, n)
    return o, unit(np.column_stack([np.cos(a), np.sin(a) * np.cos(p), np.sin(a) * np.sin(p)]) + (d - [1, 0, 0]))


def follow(opt, o, d, w, case, rng, bounces=12):
    """Sum of weights that land on the chip, its square sum, and where each ray last bounced."""
    s = opt.scene
    refl = np.array([DULL.get(n, case["plastic"]) for n in s.names])
    im, ig, idet = s.index(MIRROR), s.index(GLASS), s.index(DIODE)
    got, last = [], np.full(len(o), -1)
    by_part = np.zeros(len(s.names) + 1)
    lost = 0.0
    for _ in range(bounces):
        if not len(o):
            break
        tri, t = s.hit(o, d)
        out = tri < 0
        lost += w[out].sum()
        keep = ~out
        o, d, w, tri, t, last = o[keep], d[keep], w[keep], tri[keep], t[keep], last[keep]
        p = o + t[:, None] * d
        part = s.part[tri]
        on = (part == idet) & opt._on_chip(p)
        got.append(w[on])
        np.add.at(by_part, last[on], w[on])
        n = s.normal[tri].copy()
        n[np.sum(n * d, 1) > 0] *= -1
        shine = np.zeros(len(o), bool)
        shine[part == im] = rng.random((part == im).sum()) > case["mirror"]
        w = w * np.where(part == im, REFLECT, refl[part])
        g = np.flatnonzero(part == ig)
        w0 = w[g] / case["plastic"]
        spec = rng.random(len(g)) < 0.5
        w[g] = w0 * np.where(spec, 2 * GLASS_SHINE, 2 * case["glass"])
        shine[g] = spec
        # exact mirror surface, so its flat triangles don't blur the image
        m = np.flatnonzero(part == im)
        oc = o[m] - opt.centre
        b = np.sum(oc * d[m], 1)
        root = np.sqrt(np.maximum(b * b - np.sum(oc * oc, 1) + R * R, 0))
        q = o[m] + (-b + root)[:, None] * d[m]
        front = np.linalg.norm(q - p[m], axis=1) < 0.1
        p[m[front]] = q[front]
        n[m[front]] = (opt.centre - q[front]) / R
        step = np.where(part == im, SKIN, 2e-3)[:, None]
        d = np.where(shine[:, None], reflect(d, n), lambert(n, rng))
        o = p + step * n
        last = np.where(part == im, last, part)
        # drop faint rays at random, without bias
        floor = 1e-7
        faint = w < floor
        live = ~faint | (rng.random(len(w)) < w / floor)
        w = np.where(faint, floor, w)
        o, d, w, last = o[live], d[live], w[live], last[live]
    x = np.concatenate(got) if got else np.zeros(0)
    return x.sum(), (x**2).sum(), by_part, lost


def job(a):
    path, name, seed, n = a
    case, rng = CASES[name], np.random.default_rng(seed)
    opt = Optics(path, STRAY_PARTS)
    out = {}
    for src, share in (("main beam", 1 - case["halo"]), ("halo", case["halo"]), ("lens scatter", case["lens"])):
        o, d = {"main beam": lambda: main_beam(n, rng, 1.0, case.get("high", 0)), "halo": lambda: main_beam(n, rng, 4.0, case.get("high", 0)),
                "lens scatter": lambda: lens_scatter(n, rng)}[src]()
        k = POWER * 1e6 * share / n
        a, b, by, lost = follow(opt, o, d, np.ones(n), case, rng)
        out[src] = (a * k, b * k * k, by * k, lost * k)
    return name, out, opt.scene.names


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step", nargs="?", default="../light/cad/openopc_light.step")
    ap.add_argument("--rays", type=int, default=1_000_000)
    a = ap.parse_args()
    seeds = 3
    with Pool(4) as p:
        rows = p.map(job, [(a.step, c, s, a.rays) for c in CASES for s in range(seeds)], chunksize=1)
    print("Stray light on the photodiode, nW, and what it bounced off last (mirror not counted)")
    for c in CASES:
        mine = [r for r in rows if r[0] == c]
        names = mine[0][2] + ["straight from the source"]
        total, var, by, lost = 0, 0, 0, 0
        text = []
        for src in mine[0][1]:
            x = np.array([[r[1][src][0], r[1][src][1]] for r in mine])
            total, var = total + x[:, 0].mean(), var + x[:, 1].sum() / seeds**2
            by = by + np.mean([r[1][src][2] for r in mine], 0)
            lost += np.mean([r[1][src][3] for r in mine])
            text.append(f"{src} {1e3 * x[:, 0].mean():.2f}")
        top = sorted(zip(by, names), reverse=True)[:4]
        print(f"  {c:22s} {1e3 * total:.2f} +/- {1e3 * math.sqrt(var):.2f}   " + ", ".join(text))
        print("      " + ", ".join(f"{n} {100 * v / max(total, 1e-12):.0f}%" for v, n in top)
              + f"; {lost:.3g} uW passed out of the drawn parts")
