#!/usr/bin/env python3
"""Puts the instrument together in the 3D model, one part after another, and checks every path.

    python3 assembly_test.py ../openopc_light.step [output folder]

Needs cadquery, trimesh, python-fcl and numpy. Each step starts from the finished place and moves the
part back out along its path, in steps of 0.5 mm, past everything fitted before it. A step fails if the
part would have to cut more than 0.1 mm into something. Then a straight hex key is held in the head of
each screw, along with the room for a hand behind it. Sizes in mm. Soft parts are left out: tubes, sponge, O-rings and wires.
"""
import json
import os
import sys

import fcl
import numpy as np
import trimesh

import mirror_motion as model

SKIN = 0.1              # contact this deep is ignored, because touching parts share a surface
# The model draws no threads, so a screw and its tapped hole overlap by the thread. That much is ignored.
# The soft lip of the inlet funnel is 0.3 mm larger than its hole and snaps through it. Its force is in parts_loads.py.
THREAD = {"Socket head screw": 0.32, "Countersunk screw": 0.32, "Set screw": 0.32, "Spring plunger, M4 x 15": 0.36, "Inlet funnel": 0.32}
STEP = 0.5
# Radius of the tool that turns each kind of screw, over its corners, and its reach when it is held by the long arm.
KEYS = {"Socket head screw": None, "Countersunk screw": 1.155, "Set screw": 0.87, "Spring plunger, M4 x 15": 2.0}
SHORT_ARM = 18.0        # an L-shaped key turned round fits where this much is free
HOSES = ("Outlet hose", "Pump hose", "Short hose")
CABLES = ("Monitor cable", "Laser cable", "Pump cable", "Front cover switch cable", "Rear cover switch cable",
          "Trap switch cable", "Flow sensor cable", "Detector cable", "Ground wire", "Cable tie")
SOFT = ("Mirror seal", "Soft foam pads", "Pump tie", "Corner O-rings", "O-ring", "Focus slot pad", "Rubber foot") + HOSES + CABLES


def mesh_of(shape, fine=0.05):
    points, triangles = shape.tessellate(fine, 0.3)
    mesh = trimesh.Trimesh([p.toTuple() for p in points], triangles)
    mesh.merge_vertices(digits_vertex=5)
    return mesh


def shrunk(mesh, by):
    """The same mesh with every face moved inward."""
    corners = mesh.vertices.copy()
    normals = [[] for _ in corners]
    for face, normal in zip(mesh.faces, mesh.face_normals):
        for v in face:
            if not any(np.dot(normal, n) > 0.999 for n in normals[v]):
                normals[v].append(normal)
    for v, around in enumerate(normals):
        if around:
            corners[v] += np.clip(np.linalg.lstsq(np.array(around), np.full(len(around), -by), rcond=0.1)[0], -3 * by, 3 * by)
    return trimesh.Trimesh(corners, mesh.faces, process=False)


def solid(mesh):
    shape = fcl.BVHModel()
    shape.beginModel(len(mesh.vertices), len(mesh.faces))
    shape.addSubModel(mesh.vertices, mesh.faces)
    shape.endModel()
    return fcl.CollisionObject(shape)


def hits(a, b):
    return fcl.collide(a, b, fcl.CollisionRequest(), fcl.CollisionResult()) > 0


class Model:
    def __init__(self, path):
        self.parts = []
        for name, shape in model.load(path):
            mesh = mesh_of(shape)
            if len(mesh.faces):
                self.parts.append({"name": name, "mesh": mesh, "box": mesh.bounds, "solid": solid(mesh)})
        # The boards' parts come from other files and have no useful names, so name them by place.
        for p in self.parts:
            middle = p["box"].mean(0)
            if p["name"].startswith("solid"):
                p["name"] = "Ground wire"          # drawn in two pieces, which lose their name in the STEP file
            elif p["name"].startswith("Open CASCADE"):
                p["name"] = "Part on the main board" if middle[0] < -27 else "Part on the detector board"

    def find(self, name, where=lambda c: True):
        found = [p for p in self.parts if p["name"] == name and where(p["box"].mean(0))]
        assert found, "no part called %s there" % name
        return found


def path_points(path):
    """Offsets from the finished place outward, no farther apart than STEP."""
    points, at = [np.zeros(3)], np.zeros(3)
    for move in path:
        move = np.array(move, float)
        count = int(np.ceil(np.linalg.norm(move) / STEP))
        points += [at + move * k / count for k in range(1, count + 1)]
        at = at + move
    return points


def sweep(moving, fixed, path):
    """First collision on the way out as (distance, moving part, fixed part), or None."""
    points = path_points(path)
    low, high = np.min(points, 0), np.max(points, 0)
    for p in moving:
        p.setdefault("skin", solid(shrunk(p["mesh"], THREAD.get(p["name"], SKIN))))
    pairs = [(p, q) for p in moving for q in fixed
             if np.all(p["box"][0] + low < q["box"][1]) and np.all(q["box"][0] < p["box"][1] + high)]
    found, gone = {}, 0.0
    for k, offset in enumerate(points):
        gone += np.linalg.norm(offset - points[k - 1]) if k else 0
        for p, q in pairs:
            key = (p["name"], q["name"])
            if key in found:
                continue
            if np.all(p["box"][0] + offset < q["box"][1]) and np.all(q["box"][0] < p["box"][1] + offset):
                p["skin"].setTranslation(offset)
                if hits(p["skin"], q["solid"]):
                    found[key] = (round(gone, 1), [round(float(v), 1) for v in offset])
    return found


def steps(m):
    """(label, parts, path outward) in the order of the README."""
    s = ("Socket head screw", "Countersunk screw")
    on_main = lambda c: -108 < c[0] < -28 and c[1] < -20 and -30 < c[2] < 20
    main_board = m.find("Main board") + [p for p in m.parts if p["name"] == "Part on the main board"]
    detector = m.find("Detector board") + m.find("Photodiode") + [p for p in m.parts if p["name"] == "Part on the detector board"]
    screws = lambda test: [p for p in m.parts if p["name"] in s and test(p["box"].mean(0))]
    yield "Beam trap with its glass and strip", m.find("Beam trap") + m.find("Black glass") + m.find("Metal strip in the trap"), [[45, 0, 0]], "block"
    yield "Clamp screw of the trap", m.find("Set screw", lambda c: c[2] > 5 and c[0] > 0), "screws up", "block"
    yield "Laser monitor", m.find("Laser monitor photodiode"), [[0, 0, 30]], "block"
    yield "Monitor cap", m.find("Monitor cap"), [[0, 0, 30]], "block"
    yield "Lens tube with its lens", m.find("Lens tube") + m.find("Cylindrical lens, 50 mm"), [[-90, 0, 0]], "block"
    laser = m.find("Laser sleeve") + m.find("Laser module, 658 nm") + m.find("Focus wheel") + m.find("Set screw", lambda c: c[0] < -60 and abs(c[2]) < 1)
    yield "Laser in its sleeve, with the focus wheel", laser, [[-60, 0, 0]], "block"
    yield "Aiming and clamp screws", m.find("Set screw", lambda c: c[2] > 5 and c[0] < 0), "screws up", "block"
    yield "Spring plungers", m.find("Spring plunger, M4 x 15"), "outward", "block"
    yield "Mirror cell with its mirror", m.find("Mirror cell") + m.find("Concave mirror, 25 mm"), [[0, 40, 0]], "block"
    yield "Mirror cell screws", screws(lambda c: 8 < c[1] < 13 and abs(abs(c[0]) - 15.5) < 1), [[0, 40, 0]], "block"
    yield "Detector board", detector, [[0, -40, 0]], "block"
    yield "Detector board screws", screws(lambda c: abs(abs(c[0]) - 12) < 1 and -21 < c[1] < -18), [[0, -30, 0]], "block"
    yield "Inlet nozzle with its steel tube", m.find("Inlet nozzle") + m.find("Sample tube, 1/8 inch steel"), [[0, 0, 60]], "block"
    yield "Nozzle screws", screws(lambda c: abs(abs(c[0]) - 14.5) < 1 and 18 < c[2] < 24), [[0, 0, 40]], "block"
    yield "Outlet elbow", m.find("Outlet elbow"), [[0, 0, -50]], "block"
    yield "Outlet screws", screws(lambda c: abs(abs(c[0]) - 14.5) < 1 and -24 < c[2] < -18), [[0, 0, -40]], "block"
    yield "Cover and trap switches", m.find("Cover switch", lambda c: c[1] < 0), [[0, 8, 0], [0, 0, 60]], "base"
    yield "Rear cover switch", m.find("Cover switch", lambda c: c[1] > 0), [[0, -20, 0]], "base"
    yield "Probe socket, from inside", m.find("Outside sensor socket"), [[5, 0, 0], [0, 0, 70]], "base"
    yield "Nut of the probe socket", m.find("Outside sensor socket nut"), [[-30, 0, 0]], "base"
    yield "Optics block, all of the above on it", None, [[0, 0, 100]], "both"
    yield "Block screws, from below", screws(lambda c: c[2] < -36 and abs(c[1]) < 19 and (c[0] < -80 or c[0] > 35)), [[0, 0, -30]], "both"
    yield "Main board", main_board, [[0, 1, 0], [0, 0, 70]], "both"
    yield "Lower main board screw, from behind", screws(lambda c: on_main(c) and c[2] < 0), [[0, 40, 0]], "both"
    yield "Upper main board screws, from above", screws(lambda c: on_main(c) and c[2] > 0), [[0, 5.2, 0], [0, 0, 40]], "both"
    yield "Cooling strip", m.find("Laser cooling strip"), [[-6, 0, 0], [0, 0, 0]], "both"
    pumps = [q for n in ("Rotary vane pump", "Pump spacer", "Pump link", "Air manifold", "Air manifold lid", "Steel tube") for q in m.find(n)]
    yield "Both pumps, joined to the manifold", pumps, [[0, 0, 80]], "both"
    yield "Manifold screw, from below", screws(lambda c: abs(c[0] + 15.25) < 1 and c[1] > 25), [[0, 0, -30]], "both"
    yield "Pump deck", m.find("Pump deck"), [[13.5, 0, 0], [0, 0, 60]], "both"
    yield "Pump deck screws", screws(lambda c: c[0] > 24 and c[1] > 18 and 5 < c[2] < 25), [[0, 0, 40]], "both"
    yield "Lower filter", m.find("Inline filter", lambda c: c[2] < 10), [[0, 50, 0]], "both"
    yield "Upper filter", m.find("Inline filter", lambda c: c[2] > 10), [[0, 50, 0]], "both"
    yield "Flow sensor", m.find("Pressure sensor SDP810"), [[0, 0, 50]], "both"
    yield "Cover, with its plate", m.find("Cover") + m.find("Metal plate on the cover") + m.find("Status window"), [[0, 0, 110]], "both"
    if any(p["name"] == "Inlet funnel" for p in m.parts):
        yield "Inlet funnel", m.find("Inlet funnel"), [[0, 0, 40]], "both"
    else:
        yield "Hose fitting with its steel tube", m.find("Hose fitting") + m.find("Hose tube, 1/4 inch steel"), [[0, 0, 60]], "both"
        yield "Hose fitting screws", screws(lambda c: abs(abs(c[0]) - 11.8) < 1 and c[2] > 42), [[0, 0, 40]], "both"
    yield "Cover screws", screws(lambda c: abs(c[2] + 33) < 1 and (c[0] < -105 or c[0] > 55)), "cover", "both"
    yield "Memory card, through its slot", m.find("Micro-SD card"), [[-25, 0, 0]], "both"


def free_length(screw, fixed, most=60):
    """How far a straight key can stand out of the screw's head before it meets something, and what it meets."""
    low, high = screw["box"]
    points = screw["mesh"].vertices
    if screw["name"] in ("Socket head screw", "Countersunk screw"):
        axis = np.eye(3)[np.argmax(high - low)]
    else:
        axis = np.linalg.svd(points - points.mean(0), full_matrices=False)[2][0]
    along = (points - points.mean(0)) @ axis
    wide = lambda end: np.linalg.norm(np.cross(points[abs(along - end) < 0.3] - points.mean(0), axis), axis=1).max()
    if screw["name"] in ("Socket head screw", "Countersunk screw"):
        out = axis if wide(along.max()) > wide(along.min()) else -axis
    if screw["name"] == "Countersunk screw":
        radius = KEYS[screw["name"]]
    elif screw["name"] == "Socket head screw":
        # A screw of thread d has a head 1.83 d wide and a hex key about 0.83 d wide across its flats.
        head = wide(along.max() if out @ axis > 0 else along.min())
        radius = 0.83 * (2 * head / 1.83) / np.sqrt(3)
    else:
        middle = np.array([points.mean(0)[0], 0, 0])
        out = axis if axis @ (points.mean(0) - middle) > 0 else -axis
        radius = KEYS[screw["name"]]
    start = points.mean(0) + out * (((points - points.mean(0)) @ out).max() + 0.3)
    turn = trimesh.geometry.align_vectors([0, 0, 1], out)
    for length in range(2, most + 1, 2):
        rod = trimesh.creation.cylinder(radius, length, sections=24)
        rod.apply_transform(turn)
        rod.apply_translation(start + out * length / 2)
        key = solid(rod)
        for q in fixed:
            if np.all(rod.bounds[0] < q["box"][1]) and np.all(q["box"][0] < rod.bounds[1]) and hits(key, q["solid"]):
                return length - 2, q["name"]
    return most, ""


def main(path, out=None):
    m = Model(path)
    block, base, results = m.find("Optics block"), m.find("Base"), []
    screws_on_block = []
    for label, parts, way, where in steps(m):
        fixed = {"block": block, "base": base, "both": block + base}[where]
        if parts is None:
            parts, fixed = list(block), list(base)
        found = {}
        if isinstance(way, str):
            for p in parts:
                c = p["box"].mean(0)
                if way == "screws up":
                    out_way = np.array([0, 0, 20.0]) if abs(c[1]) < 1 else np.array([0, np.sign(c[1]), 1.0]) * 14
                elif way == "outward":
                    out_way = np.array([0, np.sign(c[1]), -1.0]) * 14
                else:
                    out_way = np.array([np.sign(c[0]) * 20.0, 0, 0])
                found.update(sweep([p], fixed, [out_way]))
        else:
            found = sweep(parts, fixed, way)
        tools = [(free_length(p, fixed + [q for q in parts if q is not p]), p) for p in parts if p["name"] in KEYS and ("crew" in label or "plunger" in label)]
        reach = min((t[0] for t in tools), default=None)
        results.append({"step": label, "key_room_mm": reach and reach[0], "key_meets": reach and reach[1], "passed": not found, "way": way if isinstance(way, str) else [list(map(float, w)) for w in way],
                        "parts": len(parts), "hits": [{"part": a, "hits": b, "after_mm": d, "offset": o} for (a, b), (d, o) in found.items()]})
        print("%-4s %-42s %s" % ("ok" if not found else "FAIL", label, "; ".join(
            "%s into %s after %.1f mm at %s" % (a, b, d, o) for (a, b), (d, o) in list(found.items())[:3]) + (
                "" if reach is None else "key has %d mm%s" % (reach[0], ", then " + reach[1] if reach[1] else " or more"))), flush=True)
        if where == "block":
            block = block + [p for p in parts if p not in block]
        elif where == "base" or label.startswith("Optics block") is False:
            base = base + [p for p in parts if p not in base]
    # What can still be reached at the end, with only the cover and the inlet part off?
    late = ("Cover", "Metal plate on the cover", "Status window", "Inlet funnel", "Hose fitting", "Hose tube, 1/4 inch steel")
    inside, open_box = [p for p in m.parts if p["name"] not in late + SOFT], []
    names = {"Aiming screw": lambda c: c[0] < -80 and c[2] > 5 and abs(c[1]) > 5, "Laser clamp screw": lambda c: c[2] > 5 and -70 < c[0] < -60}
    wanted = [(n, p) for n, test in names.items() for p in m.find("Set screw", test)]
    wanted += [("Mirror screw", p) for p in m.find("Socket head screw", lambda c: 8 < c[1] < 13 and abs(abs(c[0]) - 15.5) < 1)]
    for name, p in wanted:
        room, meets = free_length(p, [q for q in inside if q is not p])
        at = [round(float(v)) for v in p["box"].mean(0)]
        open_box.append({"screw": name, "at": at, "key_room_mm": room, "key_meets": meets})
        print("     finished, cover off: %-18s at %-15s key has %d mm%s" % (name, at, room, ", then " + meets if meets else " or more"))
    if out:
        results.append({"step": "Reach at the end", "screws": open_box})
        json.dump(results, open(os.path.join(out, "assembly.json"), "w"), indent=1)
    return m, results


if __name__ == "__main__":
    main(*sys.argv[1:3])
