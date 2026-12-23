"""Is every print file the same shape as the part in the drawing? python print_files.py

Each STL is turned to match its part in the STEP file. Then the largest distance between the two surfaces is measured, in both
directions. More than 0.06 mm means that the file was exported from an older drawing.
"""
import pathlib
import sys

import numpy as np
import trimesh

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "checks"))
from solid import manifolds

CAD = ROOT / "nano" / "cad"
PARTS = {"openopc_nano.step": {"Base": "base", "Lid": "lid", "Light path cover": "light_path_cover"},
         "mounting.step": {"Wall bracket": "wall_bracket", "Divider, open air": "divider_open"}}
LIMIT = 0.06        # mm


def turns():
    """The 24 ways to put a box down."""
    for p in ([0, 1, 2], [1, 2, 0], [2, 0, 1], [0, 2, 1], [2, 1, 0], [1, 0, 2]):
        for s in np.ndindex(2, 2, 2):
            m = np.eye(3)[p] * (1 - 2 * np.array(s))[:, None]
            if np.linalg.det(m) > 0:
                yield m


def points(m):
    return np.vstack([m.vertices, trimesh.sample.sample_surface(m, 6000, seed=1)[0]])


bad = 0
for step, names in PARTS.items():
    parts, _ = manifolds(CAD / step)
    for name, file in names.items():
        q = parts[name].to_mesh()
        a = trimesh.Trimesh(np.array(q.vert_properties)[:, :3], np.array(q.tri_verts))
        a.apply_translation(-a.bounds.mean(0))
        b = trimesh.load(CAD / "print" / f"{file}.stl")
        b.apply_translation(-b.bounds.mean(0))
        best = (np.inf, None)
        for t in turns():
            if np.abs(np.abs(t) @ b.extents - a.extents).max() < 0.5:
                d = trimesh.proximity.closest_point(a, b.vertices[::7] @ t.T)[1].mean()
                best = min(best, (d, t.tolist()), key=lambda x: x[0])
        if best[1] is None:
            far, at = np.inf, None
        else:
            b.apply_transform(trimesh.transformations.compose_matrix() @ np.block([[np.array(best[1]), np.zeros((3, 1))], [np.zeros((1, 3)), 1]]))
            far, at = 0.0, None
            for m, p in ((a, points(b)), (b, points(a))):
                d = trimesh.proximity.closest_point(m, p)[1]
                if d.max() > far:
                    far, at = float(d.max()), np.round(p[d.argmax()], 1).tolist()
        ok = far <= LIMIT and b.is_watertight
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {file}.stl: at most {far:.3f} mm from the part \"{name}\"" + ("" if ok else f", from the middle at {at}"))
print("RESULT:", "pass" if not bad else "print files are out of date")
sys.exit(bool(bad))
