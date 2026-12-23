#!/usr/bin/env python3
"""Does the laser go off before a lifted circuit board lets light out?

The board closes the light path and carries the two lid switches, which must both be pressed for the laser
to run. This turns the drawn board about each line it could swing on, both ways, and finds two angles: the one at
which the first switch lets go, and the one at which the photodiode has left its opening in the light path cover.

Axes as in stray_light.py: the board lifts towards +y.
Run: python nano/analysis/board_tilt.py [step file] [result.json]
"""
import json
import sys
from pathlib import Path

import numpy as np

import stray_light as sl

BUTTON = 0.45                       # mm a switch's button can come out before the switch opens, from its data sheet
WINDOW = 1.0                        # mm the photodiode can rise before it leaves its opening
BOARD_Y = 3.8                       # the board's lower face
CORNERS = {"screws": [(-28, 20), (-28, -6.2), (7.8, 20), (7.8, -6.2)],
           "board edge": [(-30, 22), (-30, -8.2), (9.8, 22), (9.8, -8.2)]}      # x, z
LINES = {"left": (0, 1), "right": (2, 3), "top": (0, 2), "bottom": (1, 3),
         "diagonal, top left to bottom right": (0, 3), "diagonal, bottom left to top right": (1, 2)}
ANGLES = np.radians(np.arange(0, 12, 0.02))


def turned(points, start, along, angle):
    """Points turned about a line."""
    w = points - start
    return start + w * np.cos(angle) + np.cross(along, w) * np.sin(angle) + np.outer(w @ along, along) * (1 - np.cos(angle))


def first_angle(test):
    return next((float(a) for a in ANGLES if test(a)), None)


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else sl.ROOT / "nano" / "cad" / "openopc_nano.step"
    parts = dict(sl.parts(path))
    tips = []
    for name in ("Board switch", "Board switch 2"):
        v = parts[name].vertices
        tips.append(v[v[:, 1] < v[:, 1].min() + 0.02])
    v = parts["Photodiode BPW34S"].vertices
    front = v[v[:, 1] < v[:, 1].min() + 0.06]
    rows = []
    for where, corners in CORNERS.items():
        for line, (a, b) in LINES.items():
            start, end = (np.array([corners[k][0], BOARD_Y, corners[k][1]]) for k in (a, b))
            along = (end - start) / np.linalg.norm(end - start)
            for side in (1, -1):
                def rise(points, angle):
                    return (turned(points, start, along, side * angle) - points)[:, 1]
                off = first_angle(lambda q: max(rise(t, q).min() for t in tips) >= BUTTON)
                out = first_angle(lambda q: rise(front, q).max() >= WINDOW)
                if off is None and out is None:
                    continue        # the board would have to go down into the base
                rows.append(dict(turns_about=f"{line} ({where})", direction=side,
                                 laser_off_at_deg=None if off is None else round(np.degrees(off), 2),
                                 photodiode_risen_then_mm=None if off is None else round(float(rise(front, off).max()), 2),
                                 window_open_at_deg=None if out is None else round(np.degrees(out), 2),
                                 ok=out is None or (off is not None and off < out)))
    print("%-52s %4s %10s %12s %12s" % ("board turns about", "way", "laser off", "photodiode", "light out"))
    for r in rows:
        print("%-52s %4d %8s d %9s mm %10s d  %s" % (r["turns_about"], r["direction"], r["laser_off_at_deg"], r["photodiode_risen_then_mm"],
                                                     r["window_open_at_deg"], "ok" if r["ok"] else "BAD"))
    print("Photodiode has risen at most %.2f mm when the laser goes off; light could get out at %.1f mm. Bad cases: %d of %d"
          % (max(r["photodiode_risen_then_mm"] or 0 for r in rows), WINDOW, sum(not r["ok"] for r in rows), len(rows)))
    if len(sys.argv) > 2:
        Path(sys.argv[2]).write_text(json.dumps(rows, indent=1))


if __name__ == "__main__":
    main()
