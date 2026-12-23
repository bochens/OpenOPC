#!/usr/bin/env python3
"""Tilts the laser in the 3D model by its two aiming screws and measures what it touches.

    python3 laser_aim_motion.py ../openopc_light.step

Two slanted screws push the back of the laser sleeve down, and a spring plunger opposite each one
pushes it back up. The front ring of the sleeve is the pivot, held by the clamp screw. The laser, its
focus wheel and its cooling strip move with the sleeve. Sizes in mm.

A tilt to the side moves the light at the jet by the tilt times the distance, because the sheet lens
doesn't bend light that way. A tilt up or down moves the thin sheet by the tilt times the focal length.
"""
import sys

import numpy as np

import mirror_motion as model

PIVOT = np.array([-68.0, 0, 0])
SCREWS_AT = -86.0
LENS_FOCUS = 50.0
PLUNGER_HALF = 0.75         # the plunger can move this far each way from where it is drawn
MOVES = {"Laser sleeve", "Focus wheel", "Laser cooling strip", "Laser temperature sensor"}
# Meant to touch the sleeve. The screws and the plungers follow it.
FOLLOWERS = {"Set screw", "Spring plunger, M4 x 15", "Laser cable"}


def main(path, largest=1.0, directions=range(0, 360, 45)):
    parts = model.load(path)
    is_grip = lambda n, s: n == "Set screw" and s.Center().x < -60 and abs(s.Center().z) < 1
    moving = [(n, s) for n, s in parts if n in MOVES or n.startswith("Laser module") or is_grip(n, s)]
    kept = {id(s) for _, s in moving}
    rest = [(n, model.faces(s)) for n, s in parts if id(s) not in kept and n not in FOLLOWERS]
    print("Moving: " + ", ".join(sorted(n for n, _ in moving)))
    for direction in directions:
        side, up = largest * np.cos(np.radians(direction)), largest * np.sin(np.radians(direction))
        a, b = np.radians(side), np.radians(up)
        # Turn about the upright axis, then about the level one.
        turn = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]]) @ np.array(
            [[np.cos(b), 0, -np.sin(b)], [0, 1, 0], [np.sin(b), 0, np.cos(b)]])
        shift = PIVOT - turn @ PIVOT
        at_screws = (turn @ [SCREWS_AT, 0, 0] + shift)[1:]
        screw_a, screw_b = at_screws @ [-1, 1] / np.sqrt(2), at_screws @ [1, 1] / np.sqrt(2)
        gaps = []
        for name, shape in moving:
            faces = model.faces(model.moved(shape, turn, shift))
            room = model.box(shape) + [[-2, -2, -2], [2, 2, 2]]
            for other, theirs in rest:
                close = [f for f in theirs if model.box_gap(f[1], room) == 0]
                if close:
                    gaps.append((round(model.gap(faces, close, 1), 2), name + " to " + other))
        print("side %+.1f up %+.1f degrees: light %+.2f side %+.2f up | screws %+.2f %+.2f, plungers have %.2f left | %s" % (
            side, up, -PIVOT[0] * np.tan(a), LENS_FOCUS * np.tan(b), screw_a, screw_b,
            PLUNGER_HALF - max(abs(screw_a), abs(screw_b)), "; ".join("%s %.2f" % (n, g) for g, n in sorted(gaps)[:3])), flush=True)


if __name__ == "__main__":
    main(sys.argv[1])
