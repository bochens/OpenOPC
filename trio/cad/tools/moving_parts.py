"""Turn every adjuster and lift the cover through their full travel, and measure the smallest gap to everything that stands still.

    python moving_parts.py [aim | focus | cover]

Writes results/moving_parts.csv. Each step is an exact measurement on the drawn solids, with nothing moved out of the way
except what rides along. Rubber, springs and cables that give way are listed as such below.
"""
import csv
import sys

import numpy as np

import model
from model import move, smallest_gap, turn

BEAMS = {"violet": -16, "red": 0, "green": 16}    # y of each laser, mm
PIVOT = -89.5                                     # x of the rubber ring each laser tilts about
TILT = 0.025                                      # stop of the aiming screws, radians
FOCUS = 0.6                                       # the lens moves this far each way, on a thread of 0.5 mm a turn
LIMIT = 0.03


def riders(colour):
    laser = [f"laser_{colour}", f"diode_{colour}", f"lens_{colour}", f"focus_ring_{colour}"]
    give = [f"aim_screw_{colour}1", f"aim_screw_{colour}2", f"aim_ball_{colour}", f"aim_spring_{colour}", f"aim_back_{colour}",
            f"cable_{colour}", f"sleeve_{colour}", f"putty_{colour}"]
    return laser, {(a, b) for a in give for b in laser}


def aim(solids):
    steps = np.arange(-1, 1.01, 0.2)
    ways = [(0, a) for a in steps] + [(a, 0) for a in steps] + [(a, b) for a in (-0.7, 0.7) for b in (-0.7, 0.7)]
    for colour, y in BEAMS.items():
        laser, ignore = riders(colour)
        for up, side in ways:
            tilt = turn((0, 0, 1), side * TILT) @ turn((0, 1, 0), up * TILT)
            for slide in (-FOCUS, 0, FOCUS):
                whole = move(tilt, about=(PIVOT, y, 0))
                lens = np.c_[whole[:, :3], whole[:, 3] + whole[:, :3] @ np.array([slide, 0, 0])]
                yield (f"aim {colour}", f"{1000 * up * TILT:+.0f} mrad up, {1000 * side * TILT:+.0f} sideways, lens {slide:+.1f} mm",
                       *smallest_gap(solids, {n: lens if n.startswith(("lens", "focus")) else whole for n in laser}, ignore))


def focus(solids):
    for colour, y in BEAMS.items():
        for slide in np.arange(-FOCUS, FOCUS + 0.01, 0.1):
            screwed = move(turn((1, 0, 0), slide / 0.5 * 2 * np.pi), (slide, 0, 0), (0, y, 0))
            yield (f"focus {colour}", f"{slide / 0.5:+.1f} turns",
                   *smallest_gap(solids, {f"lens_{colour}": screwed, f"focus_ring_{colour}": screwed}, {(f"lens_{colour}", f"laser_{colour}")}))


def cover(solids):
    lid = ["cover", "collar", "collar_seal", "power_socket", "data_socket", "data_seal"]
    off = ["rain_hat", *[f"cover_screw{k}" for k in range(1, 5)], "cable_power", "cable_usb"]      # out already, or a loose loop
    ignore = {(a, b) for a in lid for b in off} | {("collar_seal", "inlet_tube"), ("cover", "gasket")}
    for lift in (0.25, 0.5, 1, 1.5, 2, 3, 5, 8, 12, 16, 20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80, 90, 100):
        yield ("cover", f"lifted {lift} mm", *smallest_gap(solids, {n: move(shift=(0, 0, lift)) for n in lid}, ignore))


if __name__ == "__main__":
    solids = model.parts()
    rows = [r for name in (sys.argv[1:] or ("aim", "focus", "cover")) for r in globals()[name](solids)]
    (model.HERE / "results").mkdir(exist_ok=True)
    with open(model.HERE / "results/moving_parts.csv", "w", newline="") as f:
        table = csv.writer(f)
        table.writerow(["moved", "position", "smallest gap mm (0.6 = nothing nearer)", "between"])
        table.writerows([a, b, round(c, 3), d] for a, b, c, d in rows)
    for name in dict.fromkeys(r[0] for r in rows):
        mine = [r for r in rows if r[0] == name]
        worst = min(mine, key=lambda r: r[2])
        print(f"{name:13s} {len(mine):3d} positions, smallest gap {worst[2]:.3f} mm, {worst[3]}, at {worst[1]}: {'passed' if worst[2] > LIMIT else 'FAILED'}")
