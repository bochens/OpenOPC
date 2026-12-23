#!/usr/bin/env python3
"""How hard a flat drop from 10 cm loads the parts that hold the two pumps.

    python3 pump_mount_drop.py ../openopc_light.step [base|deck|spacer]

A drop is taken as 100 g. The pumps weigh about 65 g together, so they push with 65 N. The foam between the
pumps and the parts is left out, which is the harder case. Limit: half of what printed PETG holds between its layers.
Needs cadquery, trimesh, shapely, scipy and pyamg. Units: mm, N, MPa.
"""
import os
import sys

import numpy as np
import shapely
import trimesh
from scipy.ndimage import label

import mirror_motion as model

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../checks"))
from strength import PETG, Part

PUSH = 65.0
LIMIT = PETG["strength"] / 2


def cells(shapes, low, high, grid):
    """Cubes whose middle lies in one of the shapes, inside the box low to high. Loose bits are dropped."""
    low = np.array(low, float)
    n = np.round((np.array(high) - low) / grid).astype(int)
    full = np.zeros(n, bool)
    x, y = np.meshgrid(*(low[i] + (np.arange(n[i]) + .5) * grid for i in (0, 1)), indexing="ij")
    flat = np.c_[x.ravel(), y.ravel()]
    for shape in shapes:
        v, t = shape.tessellate(.08)
        mesh = trimesh.Trimesh([p.toTuple() for p in v], t)
        for k in range(n[2]):
            z = low[2] + (k + .5) * grid
            cut = mesh.section([0, 0, 1], [0, 0, z])
            if cut is None:
                continue
            plane, turn = cut.to_2D()
            q = (np.c_[flat, np.full(len(flat), z), np.ones(len(flat))] @ np.linalg.inv(turn).T)[:, :2]
            for area in plane.polygons_full:
                full[:, :, k] |= shapely.contains_xy(area, q[:, 0], q[:, 1]).reshape(n[0], n[1])
    parts, _ = label(full)
    size = np.bincount(parts.ravel())
    size[0] = 0
    return parts == size.argmax(), low


def check(name, part, held, push):
    moved, stress, _ = part.solve(held, push)
    worst, at = part.worst(stress, [held] + [area for area, _ in push])
    print("%-22s bends %.2f mm, %4.1f of %.1f MPa at %s  %s" % (name, moved, worst, LIMIT, np.round(at, 1), "ok" if worst <= LIMIT else "FAIL"), flush=True)


def base(p):
    b = Part(None, .6, cells=cells([p["Base"], p["Pump deck"]], (10, 13, -41), (62, 55, 20), .6))
    floor = b.box((0, 0, -42), (99, 99, -39.8))
    low, high = -14.4, -3.4                                                # the spacer's ears in their guides
    ear = lambda x, y0, y1: b.box((x - .4, y0, low), (x + .4, y1, high))
    for name, x, side in (("base, left end", 31.3, -1), ("base, right end", 38.2, 1)):
        check(name, b, floor, [(ear(x, 23.4, 25), (side * PUSH / 2, 0, 0)), (ear(x, 46, 47.6), (side * PUSH / 2, 0, 0))])
    check("base, front", b, floor, [(b.box((32.5, 22.3, low), (36.5, 23.1, high)), (0, -PUSH, 0))])
    wall = floor | b.box((10, 49.2, -30), (50, 50, 14))                    # the cover stands behind this wall
    check("base, back", b, wall, [(b.box((32.5, 47.9, low), (36.5, 48.9, high)), (0, PUSH, 0))])


def deck(p):
    d = Part(None, .5, cells=cells([p["Pump deck"]], (10.5, 16.5, 14.2), (54.5, 49.5, 22.7), .5))
    held = np.any([d.box((x - 3, y - 3, 14), (x + 3, y + 3, 15)) for x, y in ((27.5, 20), (50, 23.7), (50, 47))], 0)
    foam = [d.box((14, 27, 16.9), (20, 44, 17.6)), d.box((37, 32, 16.9), (47, 39, 17.6))]
    check("deck, upside down", d, held, [(f, (0, 0, PUSH / 2)) for f in foam])


def spacer(p):
    s = Part(None, .5, cells=cells([p["Pump spacer"]], (7.5, 23, -15), (37, 48, -3), .5))
    ears = s.box((32.4, 23, -15), (36.6, 24.8, -3)) | s.box((32.4, 46.2, -15), (36.6, 48, -3))
    for name, x, y0, y1, side in (("spacer, left end", 10.6, 30, 41, -1), ("spacer, right end", 30.2, 25, 46, 1)):
        check(name, s, ears, [(s.box((x, y0, a), (x + .8, y1, b)), (side * PUSH / 2, 0, 0)) for a, b in ((-15, -10.5), (-7.3, -3))])


if __name__ == "__main__":
    parts = {}
    for name, shape in model.load(sys.argv[1]):
        parts.setdefault(name, shape)
    for test in (base, deck, spacer):
        if len(sys.argv) < 3 or sys.argv[2] == test.__name__:
            test(parts)
