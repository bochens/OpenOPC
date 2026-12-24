"""How far do Trio's housing parts bend, and how hard are they stressed, when pressed by hand or dropped?

    python loads.py [frame | door | cover | base | plate]

Solved on the drawn shapes with checks/strength.py. A fall counts as 100 times the weight, about 10 cm onto a hard desk. The limit is
half of the stress at which the material starts to give. Writes results/loads.csv, or prints only if a part is named.
"""
import csv
import sys

import numpy as np

import model
from strength import ALUMINIUM, G, Part

FALL = 100
ASA = dict(E=1900.0, strength=25.0)                              # printed, strength between the layers
AL, PRINT = 2.7e-6, 1.07e-6                                      # kg/mm3
BATTERY = 0.3605 * G * FALL                                      # N, the 75 Wh pack in a fall
CORE = 0.772 * G * FALL                                          # N, optics block, laser arm, top tray and all they carry
CORE_AT = (-49.6, 0.0)                                           # its centre of mass, x and y
POSTS = ((-22, -15, -23.5), (-22, 15, -31), (18, -16, -23.5))    # the three seats of the optics block
ALL = 1e3
FLOOR = ((-ALL, -ALL, -45.1), (ALL, ALL, -44.3))
BOX_X, BOX_Y, BOX_Z = (-198, -161), (-19.6, 54.4), (-38.7, 31.3)  # the battery's bay in the service frame


def solve(name, solid, cube, material, held, loads, density, fall=None, bend_limit=2.0):
    part = Part(solid, cube, material)
    fixed = np.zeros(len(part.at), bool)
    for low, high in held:
        fixed |= part.box(low, high)
    pushed = [(part.box(low, high), force) for low, high, force in loads]
    bend, stress, moved = part.solve(fixed, pushed, g=fall, density=density)
    worst = part.worst(stress, [fixed] + [p for p, _ in pushed])[0]
    return [name, round(float(bend), 3), bend_limit, round(float(worst), 1), material["strength"] / 2]


def frame(s):
    f, (x0, x1), (y0, y1), (z0, z1) = s["service_frame"], BOX_X, BOX_Y, BOX_Z
    screws = [((x - 4, y - 4, -45.1), (x + 4, y + 4, -44.3)) for x, y in ((-192, -15.6), (-192, 48.4), (-165.1, -15.6), (-165.1, 48.4), (-139, -18), (-139, 20))]
    tabs = [((x - 3.1, -57.5, 38.9), (x + 3.1, -54.7, 44.7)) for x in (-156.5, -104, -122)]
    yield solve("fall onto the key, the battery pulls the door on its two screw posts", f, 0.75, ASA, [FLOOR],
                [((-200.1, -21.7, 36), (-199.2, -12.5, 42), (-58, 0, 0)), ((-200.1, 15.4, 36), (-199.2, 27.6, 42), (-53, 0, 0))], PRINT)
    yield solve("fall upside down, the battery lies on the roof of its bay", f, 0.75, ASA,
                screws + [((-200.1, 28.2, 33.6), (-152, 49.6, 34.4)), ((-200.1, 4.9, 48.2), (-160, 18.5, 49))],
                [((x0, y0, 32.1), (x1, y1, 32.9), (0, 0, BATTERY))], PRINT, (0, 0, FALL))
    yield solve("fall onto the right end, the battery leans on the wall next to the laser arm", f, 0.75, ASA, [FLOOR, ((-159.5, -29, -16), (-158.7, 29, 11))],
                [((-161.0, y0, z0), (-160.2, y1, z1), (BATTERY, 0, 0))], PRINT, (FALL, 0, 0))
    screen = 0.04 * G * FALL / 4                                 # the screen panel leans on four pads of the frame
    for side, wall, stop, sign in (("front", -20.5, ((-200.1, -22.0, -44), (-186.2, -21.2, 34)), -1), ("back", 54.5, ((-198.6, 56.0, -44), (-193.4, 56.8, 34)), 1)):
        pads = [((x - 3, -55.2, z - 3), (x + 3, -52.5, z + 3), (0, sign * screen, 0)) for x in (-103.6, -153.4) for z in (34.4, 1.6)]
        yield solve(f"fall onto the {side}, the battery leans on the {side} wall of its bay", f, 0.75, ASA, [FLOOR, stop, *tabs],
                    [((x0, wall, z0), (x1, wall + 0.8, z1), (0, sign * BATTERY, 0)), *pads], PRINT, (0, sign * FALL, 0))


def door(s):
    held = [((-201.0, y - 5.1, -40.8), (-198.3, y + 5.1, -38.9)) for y in (-5, 40)]                              # its two hooks
    held += [((-208.2, y - 3.2, z - 3.2), (-204.9, y + 3.2, z + 3.2)) for y, z in ((-17.1, 39), (24, 39), (50, 42))]  # and three screws
    yield solve("fall onto the key, the battery leans on the inside of its door", s["battery_door"], 0.75, ALUMINIUM, held,
                [((-201.8, -19, -38), (-200.9, 54, 31), (-BATTERY, 0, 0))], AL)
    yield solve("thumb, 50 N on the middle of the battery door", s["battery_door"], 0.75, ALUMINIUM, held, [((-208.4, 12, -5), (-207.6, 22, 5), (50, 0, 0))], AL)


def cover(s):
    rim = [((-ALL, -ALL, -45.1), (ALL, ALL, -43.3))]
    yield solve("thumb, 50 N on the middle of the cover top", s["cover"], 1.5, ALUMINIUM, rim, [((-81, -1, 51.5), (-71, 9, 52.8), (0, 0, -50))], AL)
    yield solve("thumb, 50 N on the top edge above the battery door", s["cover"], 1.5, ALUMINIUM, rim, [((-204.1, 12, 51.5), (-196, 22, 52.8), (0, 0, -50))], AL)
    yield solve("thumb, 50 N on the front of the cover", s["cover"], 1.5, ALUMINIUM, rim, [((-115, -61.3, 5), (-105, -60.2, 15), (0, 50, 0))], AL)


def base(s):
    """What stands on the floor, as forces: the core on its three seats (shared by its centre of mass), pump, rear plate with the main board,
    battery in the service frame, fan, connector panel, screen panel. The cover with what hangs in it presses on the rim."""
    share = np.linalg.solve(np.array([[1, 1, 1], [p[0] for p in POSTS], [p[1] for p in POSTS]], float), CORE * np.array([1, *CORE_AT]))
    top = lambda x0, x1, y0, y1: ((x0, y0, -45.45), (x1, y1, -44.55))
    inner = [((x - 5, y - 5, z - 0.6), (x + 5, y + 5, z + 0.6), (0, 0, -r)) for (x, y, z), r in zip(POSTS, share)]
    inner += [(*top(*where), (0, 0, -force)) for where, force in (((-67, -37, -54, -28), 137), ((-198, -161, -20, 54), BATTERY + 60),
                                                                 ((-160, -118, -57, 65), 60), ((-200, -172, -50, -22), 98), ((-61, 37, -57, -43), 74))]
    inner += [((-116.5, 50.6, -47.1), (2.5, 58, -45.9), (0, 0, -157))]                 # the rear plate stands in its pocket
    rim = [(*top(-204.1, 51.1, -61.1, -58), 0.33), (*top(-204.1, 51.1, 66, 69.1), 0.33), (*top(-204.1, -201, -58, 66), 0.17), (*top(48, 51.1, -58, 66), 0.17)]
    feet = [((x - 6, y - 6, -49.1), (x + 6, y + 6, -48.9)) for x, y in ((-183, -43), (-183, 56), (30, -43), (30, 56), (-22, 0))]
    yield solve("fall onto its feet, the base carries everything", s["base"], 1.0, ALUMINIUM, feet, inner + [(lo, hi, (0, 0, -883 * part)) for lo, hi, part in rim], AL, (0, 0, -FALL))
    hanging = [(lo, hi, (0, 0, -f[2])) for lo, hi, f in inner if abs(f[2]) != BATTERY + 60]      # the battery lies on the frame's roof then
    yield solve("fall upside down, the base rests on the edge of the cover all round", s["base"], 1.0, ALUMINIUM, [(lo, hi) for lo, hi, _ in rim], hanging, AL, (0, 0, FALL))


def plate(s):
    corner = 0.09 * G * FALL / 4
    held = [((x - 3.5, 50.5, -46.6), (x + 3.5, 57.0, -45.9)) for x in (-92, -72, -50, -29, -9)]      # round its five screws
    held += [((-117, 50.4, -46.6), (3, 51.8, -45.9))]                                               # and the front edge of the foot, which the fall presses on the floor
    yield solve("fall onto its front, the rear plate carries the main board", s["board_frame"], 0.6, ALUMINIUM, held,
                [((x - 3.6, 59.9, z - 3.6), (x + 3.6, 61.2, z + 3.6), (0, -corner, 0)) for x in (-113, -1) for z in (43, -39)], AL, (0, -FALL, 0), bend_limit=4.0)


if __name__ == "__main__":
    solids, rows = model.parts(), []
    for name in sys.argv[1:] or ("frame", "door", "cover", "base", "plate"):
        for r in globals()[name](solids):
            rows.append([*r, "passed" if r[3] < r[4] and r[1] < r[2] else "FAILED"])
            print(*rows[-1], sep=" | ", flush=True)
    if len(sys.argv) == 1:
        with open(model.HERE / "results/loads.csv", "w", newline="") as f:
            csv.writer(f).writerows([["load", "bends mm", "limit mm", "stress MPa", "limit MPa", "result"], *rows])
