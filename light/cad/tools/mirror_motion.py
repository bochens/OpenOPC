#!/usr/bin/env python3
"""Moves the mirror cell of the 3D model through the full travel of its four screws and measures it.

    python3 mirror_motion.py ../openopc_light.step

Needs cadquery and numpy. All sizes in mm. Laser along +x, mirror toward +y, air jet along z, jet at the origin.

How the cell is held: each screw head stops one corner from moving out, and the O-rings behind that
corner push it out. Four heads can't all touch a flat cell unless their heights agree, so the script
finds the resting place as the lowest elastic energy of the O-rings with no corner past its screw head.
It assumes a stiff cell and equal O-rings, and that friction stops the cell from sliding sideways.
"""
import itertools
import os
import sys

import cadquery as cq
import numpy as np
from OCP.BRepExtrema import BRepExtrema_DistShapeShape
from OCP.gp import gp_Trsf
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TCollection import TCollection_ExtendedString
from OCP.TDataStd import TDataStd_Name
from OCP.TDF import TDF_Label, TDF_LabelSequence
from OCP.TDocStd import TDocStd_Document
from OCP.TopLoc import TopLoc_Location
from OCP.XCAFDoc import XCAFDoc_DocumentTool

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "analysis"))
import nozzle_shadow

CORNERS = np.array([[15.5, 15.5], [-15.5, 15.5], [15.5, -15.5], [-15.5, -15.5]])   # x, z of screws 1 to 4
FLOOR = 17.0            # y of the face under the screw heads
VERTEX = 14.3           # y of the mirror's middle
BALL = np.array([0, VERTEX - nozzle_shadow.FOCUS_R, 0])    # centre of the ball the mirror is cut from
PITCH = 0.5             # M3
SQUEEZE = 1.5           # O-ring stack, 6.0 free and 4.5 at rest
SOFT = {"Mirror seal", "Corner O-rings", "O-ring"}
CARRIED = {"Mirror cell", "Concave mirror, 25 mm"}


def load(path):
    """List of (name, shape in place) for every part in the STEP file."""
    reader = STEPCAFControl_Reader()
    reader.SetNameMode(True)
    reader.ReadFile(path)
    doc = TDocStd_Document(TCollection_ExtendedString("model"))
    reader.Transfer(doc)
    tool, parts = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main()), []

    def name(label):
        text = TDataStd_Name()
        return text.Get().ToExtString() if label.FindAttribute(TDataStd_Name.GetID_s(), text) else ""

    def walk(label, place):
        target = label
        if tool.IsReference_s(label):
            target = TDF_Label()
            tool.GetReferredShape_s(label, target)
            place = place.Multiplied(tool.GetLocation_s(label))
        if tool.IsAssembly_s(target):
            inside = TDF_LabelSequence()
            tool.GetComponents_s(target, inside)
            for i in range(1, inside.Length() + 1):
                walk(inside.Value(i), place)
        else:
            parts.append((name(target) or name(label), cq.Shape.cast(tool.GetShape_s(target).Moved(place))))

    top = TDF_LabelSequence()
    tool.GetFreeShapes(top)
    for i in range(1, top.Length() + 1):
        walk(top.Value(i), TopLoc_Location())
    return parts


def rest(heads):
    """Outward movement of the four corners for the given screw head heights."""
    plane, best = np.column_stack([np.ones(4), CORNERS]), None
    for count in range(4):
        for held in itertools.combinations(range(4), count):
            # Smallest sum of squeeze squared, with the held corners exactly at their heads.
            a = plane[list(held)]
            system = np.block([[plane.T @ plane, a.T], [a, np.zeros((count, count))]])
            right = np.concatenate([plane.T @ np.full(4, SQUEEZE), np.asarray(heads)[list(held)]])
            corner = plane @ np.linalg.lstsq(system, right, rcond=None)[0][:3]
            energy = np.sum((SQUEEZE - corner) ** 2)
            if np.all(corner <= heads + 1e-9) and (best is None or energy < best[0] - 1e-12):
                best = energy, corner
    return best[1]


def pose(corner):
    """Rotation and shift of the cell, turning about the middle of the face under the heads."""
    height, by_x, by_z = np.linalg.lstsq(np.column_stack([np.ones(4), CORNERS]), corner, rcond=None)[0]
    y = np.array([-by_x, 1, -by_z]) / np.sqrt(1 + by_x**2 + by_z**2)
    x = np.array([1, by_x, 0]) / np.hypot(1, by_x)
    turn = np.column_stack([x, y, np.cross(x, y)])
    middle = np.array([0, FLOOR, 0])
    return turn, middle + [0, height, 0] - turn @ middle


def moved(shape, turn, shift):
    place = gp_Trsf()
    place.SetValues(*[float(v) for row in np.column_stack([turn, shift]) for v in row])
    return cq.Shape.cast(shape.wrapped.Moved(TopLoc_Location(place)))


def box(shape):
    b = shape.BoundingBox()
    return np.array([[b.xmin, b.ymin, b.zmin], [b.xmax, b.ymax, b.zmax]])


def box_gap(a, b):
    return np.linalg.norm(np.maximum(0, np.maximum(a[0] - b[1], b[0] - a[1])))


def faces(shape):
    return [(f, box(f)) for f in shape.Faces()]


def gap(a, b, reach=4.0):
    """Smallest distance between two lists of faces, or reach if they are farther apart. 0 means they touch."""
    pairs = sorted(((box_gap(p, q), i, j) for i, (_, p) in enumerate(a) for j, (_, q) in enumerate(b)))
    for bound, i, j in pairs:
        if bound >= reach:
            break
        reach = min(reach, BRepExtrema_DistShapeShape(a[i][0].wrapped, b[j][0].wrapped).Value())
    return reach


def travel(shape, turn, shift):
    """No point of the shape moves farther than this, because the farthest one is a corner of its box."""
    corners = np.array(list(itertools.product(*box(shape).T)))
    return np.linalg.norm(corners @ turn.T + shift - corners, axis=1).max()


def main(path, lines=None):
    parts = load(path)
    is_cell_screw = lambda n, s: n == "Socket head screw" and np.min(
        np.abs(CORNERS - [s.Center().x, s.Center().z]).sum(1)) < 0.2 and 0 < s.Center().y < 25
    carried = [(n, s) for n, s in parts if n in CARRIED]
    screws = sorted([s for n, s in parts if is_cell_screw(n, s)], key=lambda s: (-s.Center().z, -s.Center().x))
    space = [box(c) for _, c in carried]
    others = [(n, [f for f in faces(s) if min(box_gap(f[1], c) for c in space) < 4]) for n, s in parts
              if n not in CARRIED | SOFT and not is_cell_screw(n, s) and min(box_gap(box(s), c) for c in space) < 4]
    assert len(carried) == 2 and len(screws) == 4, (len(carried), len(screws))
    # Turns of screws 1 to 4, + is loosened. Screws 2 and 4 are on the laser's side, 1 and 2 on top.
    lr, ud, near_far = np.array([0, 1, 0, 1]), np.array([1, 1, 0, 0]), np.ones(4)
    cases = {"rest": 0 * lr}
    for sign, word in ((-1, "in"), (1, "out")):
        cases["left pair 1 turn " + word] = sign * lr
        cases["top pair 1 turn " + word] = sign * ud
        cases["both pairs 1 turn " + word] = sign * (lr + ud)
        cases["all four 1 turn " + word] = sign * near_far
        cases["screw 2 alone 1 turn " + word] = sign * np.array([0, 1, 0, 0])
    cases["left in, top out"] = ud - lr
    cases["left out, top in"] = lr - ud
    names = [n for n, _ in others]
    # Coiled tubes are slow to measure, so measure them once and then take off the cell's largest movement.
    coiled = lambda s: any(f.geomType() == "BSPLINE" for f, _ in s)
    coils = [(min(gap(faces(c), s) for _, c in carried), n) for n, s in others if coiled(s)]
    others = [(n, s) for n, s in others if not coiled(s)]
    if lines is None:
        print("Parts near the mirror cell: " + ", ".join(sorted(set(names))))
        print("%-27s %21s %8s %18s %8s %7s %6s" % ("screws", "mirror moves x,y,z", "loose", "O-ring squeeze", "closest", "screw", "light"))
    for label, turns in list(cases.items())[slice(*lines) if lines else slice(None)]:
        heads = PITCH * turns
        corner = rest(heads)
        turn, shift = pose(corner)
        ball = turn @ BALL + shift - BALL
        placed = {n: faces(moved(s, turn, shift)) for n, s in carried}
        gaps = [(gap(c, s), n) for c in placed.values() for n, s in others]
        moves = max(travel(s, turn, shift) for _, s in carried)
        gaps += [(g - moves, n) for g, n in coils]
        shank = []
        for screw, height in zip(screws, heads):
            # Only the shank, because the head is meant to touch.
            whole = screw.moved(cq.Location(cq.Vector(0, height, 0)))
            shank.append(gap(placed["Mirror cell"], [f for f in faces(whole) if f[1][1][1] < FLOOR + height + 0.1 and f[1][1][0] - f[1][0][0] < 3.1]))
        squeeze = (SQUEEZE - corner) / 6 * 100
        light = nozzle_shadow.share(vertex=VERTEX + ball[1], side=ball[0], up=ball[2])
        print("%-27s %+6.2f %+6.2f %+6.2f %8.2f %8.0f to %2.0f %% %8.2f %7.2f %5.0f%%  %s" % (
            label, *ball, max(heads - corner), min(squeeze), max(squeeze), min(gaps)[0], min(shank), light, min(gaps)[1]), flush=True)


if __name__ == "__main__":
    main(sys.argv[1], tuple(int(v) for v in sys.argv[2:4]) or None)
