"""Moves OpenOPC Micro's adjusters, cover, trap and plugs through their travel and measures the smallest gap to other parts.

    python moving_parts.py [focus aim cover trap plugs]

Sizes in mm. The laser runs along +x. Its sleeve tilts about the band at x = -43. A cable bends along with what it is on, so
cables are left out where they would only follow. The parts have their drawn size.
"""
import sys

import manifold3d as m3
import numpy as np

import paths
from solid import manifolds

WHAT = sys.argv[1:] or ["focus", "aim", "cover", "trap", "plugs"]
P, _ = manifolds(paths.STEP)
HOLDER, SLEEVE, WHEEL = "Laser holder with diode and lens", "Laser sleeve", "Focus wheel"
FOLLOW = ["Spring", "Spring cap", "Laser cable", "Nylon set screw", "Nylon set screw #2", "Nylon set screw #3"]
COVER = ["Cover", "Metal plate on the cover", "Switch pads in the cover"]
COVER_SCREWS = ["Countersunk screw", "Countersunk screw #2", "Countersunk screw #3"]
TRAP = ["Beam trap", "Metal plate in the trap", "Black glass", "Switch pad on the trap"]
CABLES = ["Laser cable", "Sensor cable", "Laser monitor cable", "Fan cable"]
BOARD = ["Main board", "Cover switch", "Cover switch #2", "Trap switch"]
PIVOT = np.array([-43.0, 0, 0])
PITCH = 0.5                                            # mm a turn, M9 x 0.5 thread
# each plug: way out, then two opposite corners
PLUGS = {"Laser cable": ((-1, 0, 0), (-59.7, -12.4, 17.7), (-57.12, 1.6, 21.5)),
         "Fan cable": ((-1, 0, 0), (-59.1, -20.7, 17.4), (-57.22, -16.9, 20.7)),
         "Laser monitor cable": ((-1, 0, 0), (8.16, 4.55, 17.4), (9.98, 9.65, 20.7)),
         "Sensor cable": ((1, 0, 0), (-11.88, 2.1, 17.4), (-10.0, 9.7, 20.7)),
         "Sensor cable, sensor end": ((0, 0, 1), (-3.8, 8.2, 13.42), (3.8, 11.4, 15.42))}


def shift(v):
    t = np.eye(4)
    t[:3, 3] = v
    return t


def turn(axis, degrees, at=(0, 0, 0)):
    a, at = np.radians(degrees), np.asarray(at)
    k = np.cross(np.eye(3), np.asarray(axis, float)).T
    t = np.eye(4)
    t[:3, :3] = np.eye(3) + np.sin(a) * k + (1 - np.cos(a)) * k @ k
    t[:3, 3] = at - t[:3, :3] @ at
    return t


def put(part, t):
    return part.transform(t[:3, :4])


def without(*names):
    return {n: m for n, m in P.items() if n not in names}


def gap(moved, rest, room=2.0):
    """Smallest gap over all pairs, up to room, or minus the shared volume in mm3."""
    best = (room, "nothing nearer")
    for a, m in moved.items():
        b = np.array(m.bounding_box())
        for n, o in rest.items():
            c = np.array(o.bounding_box())
            if (b[:3] - c[3:] > best[0]).any() or (c[:3] - b[3:] > best[0]).any():
                continue
            g = m.min_gap(o, room)
            if g < 1e-6:
                shared = (m ^ o).volume()
                g = -shared if shared > 1e-3 else 0.0
            if g < best[0]:
                best = (g, f"{a} / {n}")
    return best


if "focus" in WHAT:
    print("Focus wheel turned on its thread: turns, gap to the laser holder's front, gap to everything else")
    holder = {HOLDER: P[HOLDER].trim_by_plane([-1, 0, 0], 39.0 - 1e-3)}
    for turns in np.arange(-0.8, 0.81, 0.2):
        t = turn((1, 0, 0), turns * 360)
        t[0, 3] = turns * PITCH
        wheel = {WHEEL: put(P[WHEEL], t)}
        print("  %+.1f   %.2f   %.2f %s" % (turns, gap(wheel, holder)[0], *gap(wheel, without(WHEEL, HOLDER))))
if "aim" in WHAT:
    print("Laser tilted in eight directions, wheel at the front, middle and back of its travel: smallest gap, spring's length")
    rest = without(HOLDER, SLEEVE, WHEEL, *FOLLOW)
    for tilt in (1.0, 1.5, 2.0):
        gaps, spring = [], []
        for way in range(0, 360, 45):
            side = [0, np.cos(np.radians(way)), np.sin(np.radians(way))]
            t = turn(np.cross([-1, 0, 0], side), tilt, PIVOT)
            back = (t @ [-64.6, 0, 0, 1])[1:3]
            spring.append(3.9 + back @ [0.5, 0.86603])
            for dx in (-0.35, 0, 0.35):
                gaps.append(gap({HOLDER: put(P[HOLDER], t), SLEEVE: put(P[SLEEVE], t), WHEEL: put(P[WHEEL], t @ shift((dx, 0, 0)))}, rest))
        print("  %.1f degrees   %.2f %s   spring %.2f to %.2f" % (tilt, *min(gaps), min(spring), max(spring)))
if "cover" in WHAT:
    print("Cover lifted, its three screws out: lift, gap to the base, gap to everything else")
    for h in (0.1, 0.25, 0.5, 1, 1.5, 2, 3, 4, 6, 8, 10, 15, 20, 25, 30, 35, 40, 45):
        up = {n: put(P[n], shift((0, 0, h))) for n in COVER}
        print("  %5.2f   %.2f   %.2f %s" % (h, gap({"Cover": up["Cover"]}, {"Base": P["Base"]})[0], *gap(up, without("Base", *COVER, *COVER_SCREWS))))
if "trap" in WHAT:
    print("Beam trap pulled out, cover off: distance, smallest gap")
    for x in (0.1, 0.25, 0.5, 1, 2, 3, 5, 8, 10, 12, 15, 20):
        print("  %5.2f   %.2f %s" % (x, *gap({n: put(P[n], shift((x, 0, 0))) for n in TRAP}, without(*TRAP, *COVER))))
if "plugs" in WHAT:
    print("Plugs pulled straight out: free way up to 15 mm, and what stops them")
    for name, (way, low, high) in PLUGS.items():
        plug = m3.Manifold.cube(np.subtract(high, low)).translate(low)
        for where, rest in (("in the instrument", without(*CABLES, *COVER)), ("board alone", {n: P[n] for n in BOARD})):
            free, stop = 0.0, []
            for s in np.arange(0.25, 15.1, 0.25):
                stop = [n for n, m in rest.items() if (plug.translate(np.multiply(way, s)) ^ m).volume() > 1e-3]
                if stop:
                    break
                free = s
            print("  %-26s %-18s %5.2f   %s" % (name, where, free, ", ".join(stop)))
