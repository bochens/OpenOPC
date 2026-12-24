"""Trio's parts as closed solids, read from the STEP file, and helpers to move them and measure gaps. Sizes in mm.

Parts have the short names used in ../source/main.asm.txt. checks/plans/openopc_trio.names.json links them to the STEP file.
"""
import pathlib
import re
import sys

import manifold3d as m3
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE.parent / "source"
STEP = HERE.parent / "openopc_trio.step"
sys.path.insert(0, str(ROOT / "checks"))
from solid import bodies, to_manifold      # noqa: E402

ASSEMBLY = (SOURCE / "main.asm.txt").read_text()
THREADED = {p for a, b in re.findall(r"threaded\((\w+), (\w+)\)", ASSEMBLY) for p in ((a, b), (b, a))}


def triangles(path=STEP):
    """{part: corners of its triangles, n x 3 x 3}"""
    out = {}
    for name, solids in bodies(path).items():
        if "not a part" not in name:
            out[name] = np.concatenate([v[t] for v, t in solids])
    return out


def parts(path=STEP):
    out = {}
    for name, solids in bodies(path).items():
        if "not a part" not in name:
            out[name] = m3.Manifold.batch_boolean([to_manifold(v, t) for v, t in solids], m3.OpType.Add)
    return out


def box(solid):
    return np.array(solid.bounding_box())


def turn(axis, angle):
    axis = np.array(axis, float) / np.linalg.norm(axis)
    k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return np.eye(3) + np.sin(angle) * k + (1 - np.cos(angle)) * k @ k


def move(rotation=np.eye(3), shift=(0, 0, 0), about=(0, 0, 0)):
    about = np.array(about, float)
    return np.c_[rotation, np.array(shift, float) + about - rotation @ about]


def smallest_gap(solids, moves, ignore=(), near=0.6):
    """(gap, which pair) between the moved parts and all others. Negative: they overlap by that many mm3."""
    best = (near, f"nothing within {near} mm")
    for name, matrix in moves.items():
        moved = solids[name].transform(matrix.tolist())
        b = box(moved)
        for other, solid in solids.items():
            if other in moves or (name, other) in ignore or (other, name) in ignore:
                continue
            c = box(solid)
            if (b[:3] - near > c[3:]).any() or (c[:3] - near > b[3:]).any():
                continue
            shared = (moved ^ solid).volume()
            gap = -shared if shared > 2e-3 else moved.min_gap(solid, near)
            if gap < best[0]:
                best = (gap, f"{name} / {other}")
    return best


def frame_of(part, name):
    """origin and axes of a frame written in a part file"""
    text = (SOURCE / f"{part}.part.txt").read_text()
    m = re.search(rf"frame {name} = place\(origin: \[([^\]]*)\], z: \[([^\]]*)\], x: \[([^\]]*)\]", text)
    origin, z, x = (np.array([float(v) for v in g.split(",")]) for g in m.groups())
    z /= np.linalg.norm(z)
    x -= z * (x @ z)
    x /= np.linalg.norm(x)
    return origin, np.c_[x, np.cross(z, x), z]


def countersunk(name):
    return f'use {name} = part("flat_screw.part"' in ASSEMBLY


def screw(name):
    """where a screw's head sits, the way it comes out, its thread size and its length"""
    m = re.search(rf"joint {name}_in = fixed\(block\.(\w+), .*?offset_a: place\(origin: \[([^\]]*)\], z: \[([^\]]*)\]", ASSEMBLY)
    seat, out = (np.array([float(v) for v in g.split(",")]) for g in m.groups()[1:])
    if m[1] != "spot":
        origin, axes = frame_of("block", m[1])
        seat, out = origin + axes @ seat, axes @ out
    use = re.search(rf'use {name} = part\("(\w+)\.part"([^\n]*)\)', ASSEMBLY)
    size = re.search(r"\bd: ([\d.]+)", use[2])
    return seat, out / np.linalg.norm(out), float(size[1]) if size and use[1] != "set_screw" else 0.0, float(re.search(r"length: ([\d.]+)", use[2])[1])
