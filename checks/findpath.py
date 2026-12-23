"""Search for any way to take one group of parts out of another, with sliding and tilting.

    python findpath.py FILE.step --move NAME ... --fixed NAME ... [--up 60] [--states 20000]

Best-first search in small steps (--grid mm, --turn degrees), starting from the drawn place. "No way found"
after the search has run dry is strong evidence; after hitting the limit it is only a hint.
"""
import argparse
import heapq
import itertools
from multiprocessing import Process, Queue

import manifold3d as m3
import numpy as np

from solid import manifolds


def rot(ax, ay, az):
    a, b, c = np.radians([ax, ay, az])
    cx, sx, cy, sy, cz, sz = np.cos(a), np.sin(a), np.cos(b), np.sin(b), np.cos(c), np.sin(c)
    return (np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]) @ np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
            @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]))


def search(moving, fixed, up=60, limit=20000, tilt=(1, 1, 1), allow=1.0, box=40, step=1.0, turn=2.0):
    """Path as a list of (x, y, z mm, three tilts in degrees), or (None, reason)."""
    b = moving.bounding_box()
    mid = np.array([(b[i] + b[i + 3]) / 2 for i in range(3)])

    def place(s):
        r = rot(*(turn * np.array(s[3:])))
        return moving.transform(np.column_stack([r, mid - r @ mid + step * np.array(s[:3], float)]))

    fb = fixed.bounding_box()
    start = (0,) * 6
    rest = (place(start) ^ fixed).volume()
    seen, heap, best = {start: None}, [(0, 0, start)], 0
    steps = [tuple(v) for v in np.vstack([np.eye(6, dtype=int), -np.eye(6, dtype=int)]) if not any(v[3:]) or tilt[int(np.argmax(np.abs(v))) - 3]]
    tick, tried = itertools.count(1), 0
    while heap and tried < limit:
        _, _, s = heapq.heappop(heap)
        best = max(best, s[2])
        m = place(s)
        if s[2] * step >= up or m.bounding_box()[2] > fb[5]:
            path = []
            while s is not None:
                path.append(s)
                s = seen[s]
            return path[::-1], tried
        for v in steps:
            q = tuple(int(a + c) for a, c in zip(s, v))
            if q in seen or max(map(abs, q[:2])) * step > box or max(map(abs, q[3:])) * turn > 20 or q[2] * step < -3:
                continue
            tried += 1
            seen[q] = s
            if (place(q) ^ fixed).volume() <= rest + allow:
                heapq.heappush(heap, (-3 * q[2] + 0.5 * (abs(q[0]) + abs(q[1])) + 0.7 * sum(map(abs, q[3:])), next(tick), q))
    return None, f"{'search ran dry' if not heap else 'stopped'} after {tried} places, highest {best * step} mm"


def union(parts, names):
    return m3.Manifold.batch_boolean([parts[n] for n in names], m3.OpType.Add)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step")
    ap.add_argument("--move", nargs="+", required=True)
    ap.add_argument("--fixed", nargs="+", required=True)
    ap.add_argument("--up", type=int, default=60)
    ap.add_argument("--states", type=int, default=20000)
    ap.add_argument("--grid", type=float, default=1.0)
    ap.add_argument("--turn", type=float, default=2.0)
    o = ap.parse_args()
    parts, _ = manifolds(o.step, 0.03)
    path, info = search(union(parts, o.move), union(parts, o.fixed), o.up, o.states, step=o.grid, turn=o.turn)
    if path is None:
        print("NO WAY FOUND:", info)
    else:
        print(f"way found, {len(path)} steps, {info} places tried. Every fifth place (mm, then tilt about X, Y, Z in degrees):")
        for s in path[::5] + [path[-1]]:
            print("  ", tuple(o.grid * a for a in s[:3]), tuple(o.turn * a for a in s[3:]))
