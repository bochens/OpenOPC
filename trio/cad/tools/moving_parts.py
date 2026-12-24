"""Turn every adjuster and lift the cover through their full travel, and measure the smallest gap to everything that stands still.

    python moving_parts.py [aim | focus | cover | key | doors]

Writes results/moving_parts.csv. Each step is an exact measurement on the drawn solids, with nothing moved out of the way
except what rides along. Rubber, springs and cables that give way are listed as such below.
"""
import csv
import sys

import numpy as np

import model
from model import move, smallest_gap, turn

BEAMS = {"violet": -16, "red": 0, "green": 16}    # y of each laser, mm
PIVOT = -89.5                                     # x of the hard ring each laser tilts about
TILT = 0.025                                      # stop of the aiming screws, radians
FOCUS = 0.6                                       # the lens moves this far each way, on a thread of 0.5 mm a turn
LIMIT = 0.03


def riders(colour):
    laser = [f"laser_{colour}", f"diode_{colour}", f"lens_{colour}", f"focus_ring_{colour}", f"sleeve_{colour}"]     # the pivot ring rides on the holder
    give = [f"aim_screw_{colour}1", f"aim_screw_{colour}2", f"aim_ball_{colour}", f"aim_spring_{colour}", f"aim_back_{colour}",
            f"cable_{colour}", f"putty_{colour}"]
    return laser, {(a, b) for a in give for b in laser} | {(f"sleeve_{colour}", "laser_arm")} | {(f"sleeve_{colour}", b) for b in laser}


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


LID = ["cover", "collar", "collar_seal", "lamp_window", "probe_liner", "card_door", "card_door_seal", "card_door_screw", "rain_hat"]
OFF = [*[f"cover_screw{k}" for k in range(1, 5)], "door_screw1", "door_screw2", "door_screw3", "battery_door", "door_seal", "air_probe", "probe_cap"]
FOAM = ["gasket", "panel_seal", "screen_seal", "card_light_seal", "probe_seal", "inlet_tube"]      # seals, and the tube the collar slides along
LIFTS = (0.25, 0.5, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80, 90, 100)


def cover(solids):
    """Key out, battery door off: the cover lifts straight off."""
    ignore = {(a, b) for a in LID for b in OFF + FOAM + ["key_plug"]}
    for lift in LIFTS:
        yield ("cover, key out", f"lifted {lift} mm", *smallest_gap(solids, {n: move(shift=(0, 0, lift)) for n in LID}, ignore))


def key(solids):
    """Key in: the cover must stop against the key plug. A negative gap is the wanted result here."""
    ignore = {(a, b) for a in LID for b in OFF + FOAM}
    for lift in LIFTS[:8]:
        row = ("cover, key in", f"lifted {lift} mm", *smallest_gap(solids, {n: move(shift=(0, 0, lift)) for n in LID}, ignore))
        yield row
        if row[2] <= 0:
            break
    for pull in (1, 2, 4, 6, 8, 10, 14, 18, 24, 30):
        yield ("key plug", f"pulled {pull} mm", *smallest_gap(solids, {"key_plug": move(shift=(-pull, 0, 0))}))


def doors(solids):
    """Battery door: up 2.3 mm off its hooks, then away. Battery out. Card door: down 2.5 mm off its hook, then away."""
    door = ["battery_door", "door_seal"]
    ignore = {(a, b) for a in door for b in ("door_screw1", "door_screw2", "door_screw3")} | {("door_seal", "cover"), ("battery_door", "door_seal")}
    for z in (0.25, 0.5, 1, 1.5, 2, 2.3):
        yield ("battery door", f"lifted {z} mm", *smallest_gap(solids, {n: move(shift=(0, 0, z)) for n in door}, ignore))
    for x in (0.5, 1, 2, 3, 4, 6, 8, 12, 20):
        yield ("battery door", f"lifted 2.3 mm, {x} mm out", *smallest_gap(solids, {n: move(shift=(-x, 0, 2.3)) for n in door}, ignore))
    ignore = {("battery", b) for b in (*door, "door_screw1", "door_screw2", "door_screw3", "cable_battery", "lead_grommet")}
    for x in (1, 2, 5, 10, 20, 30, 40, 50, 60, 70, 80):
        yield ("battery", f"pulled {x} mm", *smallest_gap(solids, {"battery": move(shift=(-x, 0, 0))}, ignore))
    card = ["card_door", "card_door_seal"]
    ignore = {(a, "card_door_screw") for a in card} | {("card_door_seal", "cover"), ("card_door", "card_door_seal"), ("card_door_seal", "card_light_seal")}
    for z in (0.25, 0.5, 1, 1.5, 2, 2.5):
        yield ("card door", f"dropped {z} mm", *smallest_gap(solids, {n: move(shift=(0, 0, -z)) for n in card}, ignore))
    for y in (0.5, 1, 2, 3, 4, 6, 8, 12):
        yield ("card door", f"dropped 2.5 mm, {y} mm out", *smallest_gap(solids, {n: move(shift=(0, y, -2.5)) for n in card}, ignore))


if __name__ == "__main__":
    solids = model.parts()
    rows = [r for name in (sys.argv[1:] or ("aim", "focus", "cover", "key", "doors")) for r in globals()[name](solids)]
    (model.HERE / "results").mkdir(exist_ok=True)
    with open(model.HERE / "results/moving_parts.csv", "w", newline="") as f:
        table = csv.writer(f)
        table.writerow(["moved", "position", "smallest gap mm (0.6 = nothing nearer)", "between"])
        table.writerows([a, b, round(c, 3), d] for a, b, c, d in rows)
    for name in dict.fromkeys(r[0] for r in rows):
        mine = [r for r in rows if r[0] == name]
        worst = min(mine, key=lambda r: r[2])
        if name == "cover, key in":
            print(f"{name:15s} stops at {worst[1]} against {worst[3]}: {'passed' if worst[2] <= 0 and 'key_plug' in worst[3] else 'FAILED'}")
            continue
        print(f"{name:15s} {len(mine):3d} positions, smallest gap {worst[2]:.3f} mm, {worst[3]}, at {worst[1]}: {'passed' if worst[2] > LIMIT else 'FAILED'}")
