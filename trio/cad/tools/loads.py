"""How far do Trio's housing parts bend, and how hard are they stressed, when pressed by hand or dropped?

    python loads.py [cover | base | clamp | clip | plate]

Solved on the drawn shapes with checks/strength.py. A fall counts as 100 times the weight, about 10 cm onto a hard desk. The limit is
half of the stress at which the material starts to give. Writes results/loads.csv, or prints only if a part is named.
"""
import csv
import sys

import numpy as np

import model
from strength import ALUMINIUM, G, PETG, Part

FALL = 100
KG = dict(optics=0.317 + 0.124 + 0.15, pump=0.10, filter=0.008, boards=0.075, plate=0.065)     # optics: block, arm, and what they carry. boards: 30 g bare, 32 g of parts at most, 13 g of cables
AL, PRINT = 2.7e-6, 1.27e-6                                                                    # kg/mm3
ALL = 1e3


def solve(name, solid, cube, material, held, loads, density, fall=None):
    part = Part(solid, cube, material)
    fixed = np.zeros(len(part.at), bool)
    for low, high in held:
        fixed |= part.box(low, high)
    pushed = [(part.box(low, high), force) for low, high, force in loads]
    bend, stress, moved = part.solve(fixed, pushed, g=fall, density=density)
    worst = part.worst(stress, [fixed] + [p for p, _ in pushed])[0]
    return [name, round(float(bend), 3), round(float(worst), 1), material["strength"] / 2], part, moved


def cover(s):
    rim = [((-ALL, -ALL, -46), (ALL, ALL, -42.4))]
    for made, material, density in (("aluminium", ALUMINIUM, AL), ("printed", PETG, PRINT)):
        yield solve(f"thumb, 50 N on top of the {made} cover", s["cover"], 1.5, material, rim, [((-56, -2, 50.4), (-46, 8, 53.5), (0, 0, -50))], density)[0]
        yield solve(f"thumb, 50 N on the front of the {made} cover", s["cover"], 1.5, material, rim, [((-56, -50.6, 0), (-46, -47.4, 10), (0, 50, 0))], density)[0]


def base(s):
    post, side, plate = (KG["optics"] * G * FALL / 3, (KG["pump"] + KG["filter"]) * G * FALL / 2, (KG["boards"] + KG["plate"]) * G * FALL)
    feet = [((x - 7, y - 7, -49.1), (x + 7, y + 7, -48.9)) for x, y in ((-131, -37), (-131, 43), (29, -37), (29, 43))]
    loads = [((x - 5, y - 5, z - 0.6), (x + 5, y + 5, z + 0.6), (0, 0, -post)) for x, y, z in ((-22, -15, -23.5), (-22, 15, -31), (18, -16, -23.5))]
    loads += [((-88, y, -45.2), (-78, y + d, -44.8), (0, 0, -side)) for y, d in ((24, 12), (-40, 10))] + [((-98, 38, -45.2), (-3, 46, -44.8), (0, 0, -plate))]
    yield solve("fall onto the feet, base carries everything", s["base"], 1.0, ALUMINIUM, feet, loads, AL, (0, 0, -FALL))[0]


def clamp(s):
    held = [((-90, 29.3, -42), (-76, 36.1, -40.7)), ((-90, -43, -42), (-76, -35, -40.7))]
    for made, material in (("aluminium", ALUMINIUM), ("printed", PETG)):
        yield solve(f"fall upside down, pump hangs in the {made} clamp", s["pump_strap"], 0.55, material, held,
                    [((-88, 2, -13.7), (-78, 22, -13.1), (0, 0, KG["pump"] * G * FALL))], AL)[0]


def clip(s):
    """The filter, 6.35 mm thick, is pushed through a 6.25 mm opening. Solved for 1 N on each arm, then scaled to the bend it needs."""
    row, part, moved = solve("filter pushed into its printed clip", s["top_tray"], 0.4, PETG, [((-ALL, -ALL, 8.9), (ALL, ALL, 11.05))],
                             [((-91, -6.5, 28.5), (-87, -3.5, 31.5), (0, 1, 0)), ((-91, -15.5, 28.5), (-87, -12.5, 31.5), (0, -1, 0))], PRINT)
    bend = (6.35 - 6.25) / 2
    force = bend / moved[part.box((-91, -6.6, 28.5), (-87, -3.5, 31.5))][:, 1].mean()
    yield [row[0], round(bend, 3), round(row[2] * force, 1), row[3]]


def plate(s):
    corner = KG["boards"] * G * FALL / 4
    held = [((x - 4, 36, -45.1), (x + 4, 44, -44.8)) for x in (-92, -72, -50, -29, -9)]
    yield solve("fall onto the front, rear plate carries the main board", s["board_frame"], 1.1, ALUMINIUM, held,
                [((x - 3.6, 45.5, z - 3.6), (x + 3.6, 46.6, z + 3.6), (0, -corner, 0)) for x in (-113, -1) for z in (43, -39)], AL, (0, -FALL, 0))[0]


if __name__ == "__main__":
    solids, rows = model.parts(), []
    for name in sys.argv[1:] or ("cover", "base", "clamp", "clip", "plate"):
        for r in globals()[name](solids):
            rows.append([*r, "passed" if r[2] < r[3] else "FAILED"])
            print(*rows[-1], sep=" | ", flush=True)
    if len(sys.argv) == 1:
        with open(model.HERE / "results/loads.csv", "w", newline="") as f:
            csv.writer(f).writerows([["load", "bends mm", "stress MPa", "limit MPa", "result"], *rows])
