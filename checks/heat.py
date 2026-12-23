"""OpenOPC Light: how warm the laser gets, from the drawn parts.

    python heat.py [FILE.step] [--grid 1.0]

Cuts the assembly into cubes, lets heat flow through them and across the gaps between
parts, and loses it to the air inside the box and from the cover to the room by still-air
cooling. Air inside the box is taken as one temperature. No fan, no sunshine.
"""
import argparse

import numpy as np
from PIL import Image, ImageDraw
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import LinearOperator, cg

from solid import manifolds

PLASTIC, BRASS, ALU = 0.2, 115.0, 138.0           # W/m K: printed PETG with gaps, brass, 5052 aluminium
PARTS = {"Optics block": PLASTIC, "Laser module, 658 nm": BRASS, "Laser sleeve": PLASTIC, "Laser cooling strip": ALU,
         "Lens tube": PLASTIC, "Base": PLASTIC, "Mirror cell": PLASTIC}
AIR_GAP = 0.026 / 0.1e-3                          # W/m2 K across a 0.1 mm air gap between parts
GLUE = 0.8 / 0.2e-3                               # heat-conducting epoxy, 0.2 mm
H_IN, H_OUT = 8.0, 9.0                            # W/m2 K, still air plus radiation, inside and outside
COVER_AREA = 2 * (0.1765 * 0.086 + 0.088 * 0.086) + 0.1765 * 0.088


def cubes(path, grid):
    parts, _ = manifolds(path, 0.05)
    names = [n for n in PARTS if n in parts]
    lo = np.min([parts[n].bounding_box()[:3] for n in names], 0) - grid
    hi = np.max([parts[n].bounding_box()[3:] for n in names], 0) + grid
    nx, ny, nz = np.ceil((hi - lo) / grid).astype(int)
    ids = np.zeros((nx, ny, nz), np.uint8)
    for i, n in enumerate(names, 1):
        for k in range(nz):
            polys = parts[n].slice(lo[2] + (k + 0.5) * grid).to_polygons()
            if not polys:
                continue
            a = np.zeros((ny, nx), bool)
            for p in polys:
                im = Image.new("1", (nx, ny))
                q = [((x - lo[0]) / grid - 0.5, (y - lo[1]) / grid - 0.5) for x, y in p]
                if len(q) > 2:
                    ImageDraw.Draw(im).polygon(q, fill=1)
                    a ^= np.array(im)
            ids[:, :, k][a.T] = i
    return ids, names


def solve(ids, names, grid, watts, air, skip=()):
    ids = ids.copy()
    for s in skip:
        ids[ids == names.index(s) + 1] = 0
    n = np.full(ids.shape, -1)
    full = ids > 0
    n[full] = np.arange(full.sum())
    k = np.array([0] + [PARTS[x] for x in names])
    h = grid * 1e-3
    laser, strip = names.index("Laser module, 658 nm") + 1, names.index("Laser cooling strip") + 1
    rows, cols, vals = [], [], []
    loss = np.zeros(full.sum())
    for ax in range(3):
        a = tuple(slice(None, -1) if i == ax else slice(None) for i in range(3))
        b = tuple(slice(1, None) if i == ax else slice(None) for i in range(3))
        ia, ib, na, nb = ids[a], ids[b], n[a], n[b]
        both = (ia > 0) & (ib > 0)
        r = h / 2 / k[ia[both]] + h / 2 / k[ib[both]]
        x, y = ia[both], ib[both]
        glue = ((x == laser) & (y == strip)) | ((x == strip) & (y == laser))
        r += np.where(x == y, 0, np.where(glue, 1 / GLUE, 1 / AIR_GAP))
        g = h * h / r
        rows += [na[both], nb[both]]
        cols += [nb[both], na[both]]
        vals += [g, g]
        for m, i in (((ia > 0) & (ib == 0), na), ((ia == 0) & (ib > 0), nb)):
            q = ids[a][m] if i is na else ids[b][m]
            np.add.at(loss, i[m], h * h / (1 / H_IN + h / 2 / k[q]))
    m = coo_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols))), shape=(len(loss),) * 2).tocsr()
    d = np.asarray(m.sum(1)).ravel() + loss
    A = diags(d) - m
    src = ids[full] == laser
    b = np.where(src, watts / src.sum(), 0)
    t, info = cg(A, b, rtol=1e-7, maxiter=20000, M=LinearOperator(A.shape, lambda v: v / d))
    assert info == 0 and abs((loss * t).sum() / watts - 1) < 0.01          # all heat must leave
    return air + t[src].mean(), air + t[src].max()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step", nargs="?", default="../light/cad/openopc_light.step")
    ap.add_argument("--grid", type=float, default=1.0)
    o = ap.parse_args()
    ids, names = cubes(o.step, o.grid)
    print("Degrees C above the room, laser holder (average / hottest)")
    for label, box, laser in (("usual: 130 mA, 2 W in the box", 2.0, 0.13 * 2.5 - 0.06), ("worst: 150 mA, pump at full load, 4 W", 4.0, 0.15 * 3.0 - 0.04)):
        air = box / COVER_AREA * (1 / H_IN + 1 / H_OUT + 3e-3 / PLASTIC)
        for what, skip in (("with cooling strip", ()), ("without it", ("Laser cooling strip",))):
            a, b = solve(ids, names, o.grid, laser, air, skip)
            print(f"  {label:40s} box air +{air:.0f}, laser {what:20s} +{a:.0f} / +{b:.0f}")
