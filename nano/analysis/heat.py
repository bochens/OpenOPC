#!/usr/bin/env python3
"""How warm the OpenOPC Nano gets, from the drawn parts.

Cuts the assembly into 0.5 mm cubes, puts each part's heat where that part sits on the circuit board, and lets the
heat flow through plastic, board, brass and still air to the outside, where still air takes it away. Once with the fan
stopped, and once with the fan's 16.5 cm3/s carrying out half of the heat that it could. Calculated, not measured.
Needs numpy, scipy, pillow, manifold3d and cadquery. Run: python nano/analysis/heat.py [step file]
"""
import re
import sys
from pathlib import Path

import manifold3d as m3
import numpy as np
from PIL import Image, ImageDraw
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import LinearOperator, cg

from stray_light import ROOT, parts

GRID = 0.5                                     # mm
RESIN, BRASS, FR4, FR4_THIN, AIR, SILICON = 0.2, 115.0, 22.0, 0.35, 0.035, 1.0   # W/m K. Board: along its copper, and through
FAN_AIR = 0.5 * 16.5e-6 * 1.17 * 1006          # W/K, half of what 16.5 cm3/s could carry
OUT = 9.0                                      # W/m2 K, still air plus radiation
BODY = np.array([[-31.4, -4.4, -9.6], [11.2, 7.6, 23.4]])   # mm, the box without its screw ears, which would only cool it a little more
ELECTRONIC = re.compile(r"(R|C|U|Q|D|F|J|L|FB|TP)\d+$")
# watts: usual, and worst case (hot day, laser at its largest set current, fan at full voltage, 5.25 V supply)
HEAT = {"Laser in its holder": (0.045, 0.090), "Q4": (0.040, 0.065), "R43": (0.035, 0.083), "U2": (0.060, 0.100), "U3": (0.020, 0.030),
        "U4": (0.045, 0.080),
        "U5": (0.080, 0.120), "Fan": (0.10, 0.18)}
LIMITS = {"Laser in its holder": 60}           # C, the firmware's cut-off for Light's laser


def cubes(path):
    found = {}
    for name, mesh in parts(path):
        mesh.merge_vertices()
        found.setdefault("Board" if name.startswith("=>") else name, []).append(mesh)
    lo = BODY[0] - GRID / 2
    n = np.ceil((BODY[1] + GRID / 2 - lo) / GRID).astype(int)
    k = np.full(n, AIR)
    kind = np.zeros(n, np.int16)               # 0: air, else number of the part
    names = [""]
    for name, meshes in found.items():
        if name in ("Laser light", "Foam seal"):
            continue
        names.append(name)
        for mesh in meshes:
            solid = m3.Manifold(m3.Mesh(np.asarray(mesh.vertices, np.float32), np.asarray(mesh.faces, np.uint32)))
            for z in range(n[2]):
                a = np.zeros((n[1], n[0]), bool)
                for p in solid.slice(float(lo[2] + (z + 0.5) * GRID)).to_polygons():
                    im = Image.new("1", (int(n[0]), int(n[1])))
                    q = [((x - lo[0]) / GRID - 0.5, (y - lo[1]) / GRID - 0.5) for x, y in p]
                    if len(q) > 2:
                        ImageDraw.Draw(im).polygon(q, fill=1)
                        a ^= np.array(im)
                kind[:, :, z][a.T] = len(names) - 1
                k[:, :, z][a.T] = (FR4 if name == "Board" else BRASS if re.search("nozzle|laser|insert|screw", name, re.I)
                                   else SILICON if ELECTRONIC.match(name) else RESIN)
    return k, kind, names


def solve(k, kind, names, watts, carried=0.0):
    h, n = GRID * 1e-3, k.size
    idx = np.arange(n).reshape(k.shape)
    board = names.index("Board")
    rows, cols, vals, loss = [], [], [], np.zeros(n)
    for ax in range(3):
        a = tuple(slice(None, -1) if i == ax else slice(None) for i in range(3))
        b = tuple(slice(1, None) if i == ax else slice(None) for i in range(3))
        ka = np.where((kind == board) & (ax == 1), FR4_THIN, k)      # poor through the board, good along it
        g = 2 * h / (1 / ka[a] + 1 / ka[b])
        rows += [idx[a].ravel(), idx[b].ravel()]
        cols += [idx[b].ravel(), idx[a].ravel()]
        vals += [g.ravel(), g.ravel()]
        for side in (0, -1):
            f = tuple(side if i == ax else slice(None) for i in range(3))
            loss[idx[f].ravel()] += (h * h / (1 / OUT + h / 2 / ka[f])).ravel()
    m = coo_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols))), shape=(n, n)).tocsr()
    loose = kind.ravel() == 0                                   # air inside the module
    loss[loose] += carried / loose.sum()
    d = np.asarray(m.sum(1)).ravel() + loss
    src = np.zeros(n)
    for name, w in watts.items():
        cells = np.flatnonzero(kind.ravel() == names.index(name))
        src[cells] += w / len(cells)
    t, info = cg(diags(d) - m, src, rtol=1e-8, maxiter=30000, M=LinearOperator((n, n), lambda v: v / d))
    assert info == 0 and abs((loss * t).sum() / src.sum() - 1) < 0.01           # all the heat must leave
    return t.reshape(k.shape)


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "nano" / "cad" / "openopc_nano.step"
    k, kind, names = cubes(path)
    out = []
    print("Degrees C above the air around the module, average of each part")
    for i, label, fan in ((0, "usual", FAN_AIR), (0, "usual, fan stopped", 0), (1, "worst case", FAN_AIR), (1, "worst, fan stopped", 0)):
        watts = {n: w[i] for n, w in HEAT.items() if w[i]}
        t = solve(k, kind, names, watts, fan)
        out.append(t)
        at = lambda n: t[kind == names.index(n)].mean()
        skin = max(t[0].max(), t[-1].max(), t[:, 0].max(), t[:, -1].max(), t[:, :, 0].max(), t[:, :, -1].max())
        print("  %-19s %.2f W: " % (label, sum(watts.values())) + ", ".join("%s +%.0f" % (n, at(n)) for n in
              ("Laser in its holder", "Photodiode D2", "U5", "U2", "U4", "Q4", "R43", "Board")) + ", hottest outside spot +%.0f" % skin)
        print("  %-19s room temperature at which the laser reaches 60 C: %.0f C" % ("", 60 - at("Laser in its holder")))
    return k, kind, names, out


if __name__ == "__main__":
    main()
