"""Trace rays through the drawn parts of an assembly (Embree).

Every surface comes from the STEP file. A scene is a set of parts, each with its own
triangles, which can be shifted or turned to test misalignment.
"""
import numpy as np
from embreex import rtcore_scene as rtcs
from embreex.mesh_construction import TriangleMesh

from solid import bodies


def turn(axis, angle):
    """Rotation matrix about axis by angle in radians."""
    a = np.asarray(axis, float)
    a = a / np.linalg.norm(a)
    k = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(angle) * k + (1 - np.cos(angle)) * k @ k


class Scene:
    def __init__(self, path, names, tol=0.02):
        found = bodies(path, tol)
        missing = [n for n in names if n not in found]
        if missing:
            raise SystemExit(f"not in the model: {missing}")
        self.names = list(names)
        self.home = {}
        for n in names:
            vs, ts, k = [], [], 0
            for v, t in found[n]:
                vs.append(v)
                ts.append(t + k)
                k += len(v)
            self.home[n] = (np.vstack(vs), np.vstack(ts))
        self.place()

    def place(self, moves=None):
        """moves: {part: (rotation matrix, pivot, shift)}. Parts not named stay as drawn."""
        vs, ts, ids, k = [], [], [], 0
        for i, n in enumerate(self.names):
            v, t = self.home[n]
            if moves and n in moves:
                r, pivot, shift = moves[n]
                v = (v - pivot) @ r.T + pivot + shift
            vs.append(v)
            ts.append(t + k)
            ids.append(np.full(len(t), i))
            k += len(v)
        self.v, self.t, self.part = np.vstack(vs), np.vstack(ts), np.concatenate(ids)
        tri = self.v[self.t]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        size = np.linalg.norm(n, axis=1)
        self.normal = n / np.maximum(size, 1e-30)[:, None]
        self.area = size / 2
        self.scene = rtcs.EmbreeScene()
        self.mesh = TriangleMesh(self.scene, self.v.astype(np.float32), self.t.astype(np.int32))

    def index(self, name):
        return self.names.index(name)

    def hit(self, origin, direction):
        """(triangle or -1, distance) of the first surface each ray meets."""
        out = self.scene.run(origin.astype(np.float32), direction.astype(np.float32), query="INTERSECT", output=True)
        tri = np.where(out["geomID"] >= 0, out["primID"], -1).astype(np.int64)
        return tri, out["tfar"].astype(float)

    def part_of(self, tri):
        return np.where(tri >= 0, self.part[tri], -1)

    def clear(self, a, b, skin=2e-3):
        """True where nothing stands between points a and b."""
        d = b - a
        length = np.linalg.norm(d, axis=1)
        d = d / length[:, None]
        tri, t = self.hit(a + d * skin, d)
        return (tri < 0) | (t > length - 2 * skin)


def sphere_points(n):
    """n even directions over the full sphere."""
    k = np.arange(n) + 0.5
    c, a = 1 - 2 * k / n, np.pi * (1 + 5**0.5) * k
    s = np.sqrt(1 - c * c)
    return np.column_stack([c, s * np.cos(a), s * np.sin(a)])


def lambert(normal, rng):
    """One cosine-weighted direction about each normal."""
    n = len(normal)
    z = rng.normal(size=(n, 3))
    z /= np.linalg.norm(z, axis=1)[:, None]
    d = normal + z
    size = np.linalg.norm(d, axis=1)
    bad = size < 1e-9
    d[bad], size[bad] = normal[bad], 1.0
    return d / size[:, None]


def reflect(d, n):
    return d - 2 * np.sum(d * n, 1)[:, None] * n
