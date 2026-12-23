"""Turn STEP shapes into closed triangle solids (manifold3d) for fast collision checks.

Flat faces are exact. Curved faces are off by at most TOL mm.
"""
import hashlib
import json
import pathlib
import os

import manifold3d as m3
import numpy as np
import pymeshfix
from OCP.BRep import BRep_Tool
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.BRepTools import BRepTools
from OCP.TopAbs import TopAbs_FACE, TopAbs_REVERSED
from OCP.TopExp import TopExp_Explorer
from OCP.TopLoc import TopLoc_Location
from OCP.TopoDS import TopoDS

from assembly import load, solids

TOL = 0.01


def triangles(shape, tol=TOL):
    """Vertices and outward triangles of a shape, one array pair for the whole shape."""
    BRepMesh_IncrementalMesh(shape, tol, False, 0.15 * max(1, tol / TOL)**0.5, True)
    vs, ts, n = [], [], 0
    e = TopExp_Explorer(shape, TopAbs_FACE)
    while e.More():
        f = TopoDS.Face_s(e.Current())
        e.Next()
        loc = TopLoc_Location()
        t = BRep_Tool.Triangulation_s(f, loc)
        if t is None:
            continue
        trsf = loc.Transformation()
        pts = [t.Node(i).Transformed(trsf) for i in range(1, t.NbNodes() + 1)]
        tri = np.array([t.Triangle(i).Get() for i in range(1, t.NbTriangles() + 1)]) - 1
        if (f.Orientation() == TopAbs_REVERSED) != trsf.IsNegative():
            tri = tri[:, ::-1]
        vs.append(np.array([(p.X(), p.Y(), p.Z()) for p in pts]))
        ts.append(tri + n)
        n += len(pts)
    return (np.vstack(vs), np.vstack(ts)) if vs else (np.zeros((0, 3)), np.zeros((0, 3), int))


def weld(v, t, step=1e-5):
    key = np.round(v / step).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    t = inv.reshape(-1)[t]
    ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
    return v[first], t[ok]


def to_manifold(v, t):
    v, t = weld(v, t)
    mesh = m3.Mesh(vert_properties=v.astype(np.float32), tri_verts=t.astype(np.uint32))
    mesh.merge()
    try:
        return m3.Manifold(mesh)
    except m3.ManifoldError:                           # some versions raise, others return an empty solid with a status
        return None


def closed(v, t):
    e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1)
    return len(t) and (np.unique(e, axis=0, return_counts=True)[1] == 2).all()


def mesh(shape, tol):
    """Welded triangles. A long bent tube can come out with cracks at one fineness and whole at another."""
    for k in (1, 3, 8):
        BRepTools.Clean_s(shape)
        v, t = weld(*triangles(shape, tol * k))
        if closed(v, t):
            return v, t
    # last resort: cut out the cracked triangles and close the hole. Only for tubes and other soft shapes
    fix = pymeshfix.MeshFix(v, t)
    fix.repair()
    return weld(np.array(fix.points), np.array(fix.faces))


def cache_folder():
    d = pathlib.Path(os.environ.get("XDG_CACHE_HOME", pathlib.Path.home() / ".cache")) / "openopc-checks"
    d.mkdir(parents=True, exist_ok=True, mode=0o700)
    return d


def read_stl(path):
    """Binary STL file: corners of each triangle, welded."""
    raw = np.fromfile(path, np.uint8)[84:].reshape(-1, 50)
    v = raw[:, 12:48].copy().view("<f4").reshape(-1, 3).astype(float)
    return weld(v, np.arange(len(v)).reshape(-1, 3), 1e-4)


def bodies(path, tol=TOL):
    """{name: [(vertices, triangles) of each solid]} for a STEP assembly, or for a folder with one STL file per part.
    plans/<file>.names.json, if there is one, gives parts the names that the plan uses."""
    path = pathlib.Path(path)
    if path.is_dir():
        return {f.stem: [read_stl(f)] for f in sorted(path.glob("*.stl"))}
    names = pathlib.Path(__file__).parent / "plans" / f"{path.stem}.names.json"
    short = json.loads(names.read_text()) if names.exists() else {}
    return {short.get(n, n): b for n, b in step_bodies(path, tol).items()}


def step_bodies(path, tol):
    """The same for a STEP file, with its own names. Kept in your own cache folder, since it is slow."""
    key = hashlib.sha256(path.read_bytes() + f"3 {tol}".encode()).hexdigest()[:16]
    keep = cache_folder() / f"mesh_{key}.npz"
    if keep.exists():
        with np.load(keep) as z:
            names = z["names"].tolist()
            out = {n: [] for n in names}
            for i, n in enumerate(z["owner"]):
                out[names[n]].append((z[f"v{i}"], z[f"t{i}"]))
        return out
    out = {p.name: [mesh(s, tol) for s in (solids(p.shape) or [p.shape])] for p in load(path)}
    flat = [(n, v, t) for n, name in enumerate(out) for v, t in out[name]]
    part = keep.with_suffix(f".{os.getpid()}.npz")
    np.savez(part, names=np.array(list(out)), owner=np.array([n for n, _, _ in flat]),
             **{f"v{i}": v for i, (_, v, _) in enumerate(flat)}, **{f"t{i}": t for i, (_, _, t) in enumerate(flat)})
    part.replace(keep)
    return out


def manifolds(path, tol=TOL):
    """{name: Manifold}, plus the names of parts that are not closed solids."""
    out, bad = {}, []
    for name, pieces in bodies(path, tol).items():
        ms = [to_manifold(v, t) for v, t in pieces if len(t)]
        good = [m for m in ms if m is not None and m.status() == m3.Error.NoError]
        if len(good) < len(ms) or not ms:
            bad.append((name, len(ms) - len(good), len(ms)))
        ms = good
        if ms:
            out[name] = m3.Manifold.batch_boolean(ms, m3.OpType.Add) if len(ms) > 1 else ms[0]
    return out, bad
