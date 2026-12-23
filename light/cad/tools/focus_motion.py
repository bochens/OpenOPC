#!/usr/bin/env python3
"""Turns the laser's focus wheel in the 3D model and swings the hex key through the slot.

    python3 focus_motion.py ../openopc_light.step

The wheel is glued to the lens, and the lens moves 0.5 mm along the laser for each turn (M9 x 0.5).
For each lens position the script measures the free space round the wheel, then swings the key
through the slot and measures the space round the key. The cover is off while focusing. Sizes in mm.
"""
import sys

import cadquery as cq
import numpy as np

import mirror_motion as model

PITCH = 0.5
KEY_RADIUS = 1.5 / np.sqrt(3)       # a 1.5 mm hex key, measured over its corners
HOLE_BOTTOM = 5.6                   # distance from the laser's axis to the bottom of the wheel's holes
HOLE_AT = 2.8                       # the holes' distance in front of the laser holder
HOLE_SPACING = 30                   # degrees


def main(path, only=(-1, 0, 1)):
    parts = model.load(path)
    wheel = next(s for n, s in parts if n == "Focus wheel")
    start = model.box(wheel)[0][0] - 0.8            # front face of the laser holder
    rest = [(n, s) for n, s in parts if n not in ("Focus wheel", "Cover", "Focus slot pad")]
    space = model.box(wheel) + [[-2, -2, -2], [2, 2, 2]]
    reach = np.array([[start, -30, 0], [start + 6, 30, 62]])       # everywhere the key can be
    round_key = [(n, [f for f in model.faces(s) if model.box_gap(f[1], reach) == 0]) for n, s in rest
                 if model.box_gap(model.box(s), reach) == 0]
    round_wheel = [(n, [f for f in model.faces(s) if model.box_gap(f[1], space) == 0]) for n, s in rest
                   if model.box_gap(model.box(s), space) == 0]
    print("Parts near the wheel: " + ", ".join(sorted(set(n for n, f in round_wheel if f))))
    for turns in only:
        shift = PITCH * turns
        placed = model.faces(wheel.moved(cq.Location(cq.Vector(shift, 0, 0))))
        gaps = sorted((round(model.gap(placed, f), 2), n) for n, f in round_wheel if f)
        print("lens %+.1f mm: wheel clears " % shift + ", ".join("%s %.2f" % (n, g) for g, n in gaps[:4]), flush=True)
        free = []
        for angle in np.arange(-26, 26.1, 2):
            a = np.radians(angle)
            way = cq.Vector(0, np.sin(a), np.cos(a))
            key = cq.Solid.makeCylinder(KEY_RADIUS, 60 - HOLE_BOTTOM, cq.Vector(start + HOLE_AT + shift, 0, 0) + way * HOLE_BOTTOM, way)
            faces, room = model.faces(key), model.box(key) + [[-1, -1, -1], [1, 1, 1]]
            clear = min([(model.gap(faces, [f for f in s if model.box_gap(f[1], room) == 0], 1), n)
                         for n, s in round_key], default=(1, "nothing"))
            free.append((angle, *clear))
        good = [a for a, g, _ in free if g > 0.05]
        swing = max(good) - min(good) if good else 0
        print("              key swings %+.0f to %+.0f degrees, %.0f in all, and one step needs %d. Tightest %.2f to %s" % (
            min(good, default=0), max(good, default=0), swing, HOLE_SPACING, *min((g, n) for a, g, n in free if a in good)), flush=True)


if __name__ == "__main__":
    main(sys.argv[1])
