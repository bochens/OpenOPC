#!/usr/bin/env python3
"""Can air reach the OpenOPC Nano's light path by any way other than the nozzle?

Fills a grid of 0.05 mm cubes from the drawn parts (nano/cad/openopc_nano.step), plugs the two ways that air should
take (the nozzle's hole and the passage to the fan), and then spreads out from the place where the air jet crosses
the light. If that reaches the space around the circuit board, there is a leak. Gaps narrower than one cube are not seen,
and neither is silicone that a builder leaves out.

Also runs with one seal missing at a time, to show that the check finds a leak when there is one.
Needs numpy, scipy, cadquery, trimesh and embreex.
Run: python nano/analysis/leaks.py [step file]
"""
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage

from stray_light import parts

CUBE = 0.05                                             # mm
LOW, HIGH = np.array([-31.6, -4.6, -9.8]), np.array([11.4, 7.8, 23.6])
JET, BOARD_SPACE, DUCT = (0, 0, -1.5), (-15, 3.3, -6), (-6, -1, -6)      # places in the air, mm
PLUGS = [((-1.2, -1, 3), (1.2, 1, 3.6)), ((-7.6, -3.4, 0), (-4.6, -1.9, 0.3))]    # nozzle, passage to the fan
SEALS = ["Photodiode foam", "Silicone behind the nozzle", "Silicone around the glass rod", "Silicone under the light path cover"]
SHAPE = np.round((HIGH - LOW) / CUBE).astype(int)


def cube(place):
    return tuple(((np.array(place) - LOW) / CUBE).astype(int))


def fill(mesh):
    """True for every cube inside a closed mesh. A ray that grazes an edge can go wrong, so three rays vote on each cube."""
    votes = [cast(mesh, *shift) for shift in ((0.0041, 0.0051), (-0.0067, 0.0023), (0.0019, -0.0083))]
    return votes[0] & votes[1] | votes[0] & votes[2] | votes[1] & votes[2]


def cast(mesh, dx, dz):
    """One vote: counts where rays along y go in and out. dx and dz move the rays a little off the cubes' middles."""
    solid = np.zeros(SHAPE, bool)
    x = LOW[0] + (np.arange(SHAPE[0]) + 0.5) * CUBE + dx
    z = LOW[2] + (np.arange(SHAPE[2]) + 0.5) * CUBE + dz
    a, b = mesh.bounds
    i, k = np.flatnonzero((x > a[0]) & (x < b[0])), np.flatnonzero((z > a[2]) & (z < b[2]))
    if not len(i) or not len(k):
        return solid
    i, k = (v.ravel() for v in np.meshgrid(i, k, indexing="ij"))
    start = np.c_[x[i], np.full(len(i), a[1] - 1), z[k]]
    place, ray, _ = mesh.ray.intersects_location(start, np.tile([0, 1.0, 0], (len(start), 1)), multiple_hits=True)
    order = np.lexsort((place[:, 1], ray))
    ray, y = ray[order], place[order, 1]
    new = np.r_[True, (np.diff(ray) != 0) | (np.diff(y) > 1e-5)] if len(ray) else np.zeros(0, bool)
    ray, y = ray[new], y[new]
    count = np.bincount(ray, minlength=len(start))
    even = count[ray] % 2 == 0
    if (count % 2).sum() > 50:
        raise SystemExit("a part is not closed")
    ray, y = ray[even], y[even]
    edge = np.clip(np.ceil((y - LOW[1]) / CUBE - 0.5), 0, SHAPE[1]).astype(int)
    for first in range(0, len(start), 200000):
        n = min(200000, len(start) - first)
        mine = (ray >= first) & (ray < first + n)
        step = np.zeros((n, SHAPE[1] + 1), np.int16)
        sign = np.where(np.arange(len(ray)) % 2 == 0, 1, -1)[mine]
        np.add.at(step, (ray[mine] - first, edge[mine]), sign)
        solid[i[first:first + n], :, k[first:first + n]] |= np.cumsum(step, 1)[:, :-1] > 0
    return solid


def flood(solid):
    air = ~solid
    for a, b in PLUGS:
        a, b = cube(a), cube(b)
        air[a[0]:b[0], a[1]:b[1], a[2]:b[2]] = False
    label, _ = ndimage.label(air)
    jet = label[cube(JET)]
    assert jet and label[cube(BOARD_SPACE)] and label[1, 1, 1]
    return dict(volume=(label == jet).sum() * CUBE**3, duct=label[cube(DUCT)] == jet,
                board=label[cube(BOARD_SPACE)] == jet, outside=label[1, 1, 1] == jet)


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "cad" / "openopc_nano.step"
    base, seals, group = np.zeros(SHAPE, bool), {}, None
    for name, mesh in parts(path):
        if name == "Laser light":                       # a drawing aid, not a part
            continue
        if name.startswith("solid"):                    # the silicone under the cover is several pieces
            name = SEALS[3]
        if name in SEALS:
            seals[name] = seals.get(name, False) | fill(mesh)
        else:
            base |= fill(mesh)
    assert set(seals) == set(SEALS), set(SEALS) - set(seals)
    print("Air that starts where the jet crosses the light, with the nozzle and the passage to the fan plugged")
    print("%-48s %12s %18s %14s" % ("case", "fills, mm3", "gets to the board", "gets outside"))
    for missing in [None] + SEALS:
        solid = base.copy()
        for name, s in seals.items():
            if name != missing:
                solid |= s
        r = flood(solid)
        assert r["duct"]
        case = "as drawn" if missing is None else "without: " + missing
        print("%-48s %12.0f %18s %14s" % (case, r["volume"], *("YES" if r[k] else "no" for k in ("board", "outside"))))


if __name__ == "__main__":
    main()
