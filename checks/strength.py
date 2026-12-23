"""How far a printed part bends and how hard it is stressed, from its drawn shape.

    python strength.py --test                         # a beam with a known answer
    from strength import Part                         # used by plans/*.py

The part is cut into cubes. Every cube is an elastic brick that can also bend by itself (extra
bending shapes, removed before solving), so a wall that is one or two cubes thick still bends
correctly. The cube size must divide the wall thickness, or a thin wall comes out much too soft or stiff.
"""
import argparse

import numpy as np
import pyamg
from PIL import Image, ImageDraw
from scipy.sparse import coo_matrix

# weakest direction of a print, between layers. E in MPa, strength in MPa
PETG = dict(E=1600.0, strength=25.0)
RESIN = dict(E=2000.0, strength=35.0)
ALUMINIUM = dict(E=68900.0, strength=240.0)            # 6061-T6, where it starts to bend for good
G = 9.81

CORNERS = np.array([[x, y, z] for x in (0, 1) for y in (0, 1) for z in (0, 1)])


def shapes(p):
    """Strain matrix of a unit cube at p (each -1 to 1): 24 corner and 9 bending columns."""
    s = 2 * CORNERS - 1
    f = 1 + s * p
    d = np.stack([s[:, 0] * f[:, 1] * f[:, 2], s[:, 1] * f[:, 0] * f[:, 2], s[:, 2] * f[:, 0] * f[:, 1]], 1) / 8 * 2
    d = np.vstack([d, -2 * np.diag(p) * 2])                # bubbles 1 - p^2 in each direction
    b = np.zeros((6, 33))
    for i, (x, y, z) in enumerate(d):
        b[:, 3 * i:3 * i + 3] = [[x, 0, 0], [0, y, 0], [0, 0, z], [y, x, 0], [0, z, y], [z, 0, x]]
    return b


def brick(nu=0.36):
    """Stiffness of a cube with side 1 and E = 1, and the matrices that give corner stresses."""
    c = np.zeros((6, 6))
    c[:3, :3] = nu
    c[np.arange(3), np.arange(3)] = 1 - nu
    c[np.arange(3, 6), np.arange(3, 6)] = (1 - 2 * nu) / 2
    c /= (1 + nu) * (1 - 2 * nu)
    q = 1 / np.sqrt(3)
    k = sum(shapes(q * (2 * p - 1)).T @ c @ shapes(q * (2 * p - 1)) for p in CORNERS) / 8
    back = -np.linalg.solve(k[24:, 24:], k[24:, :24])
    ke = k[:24, :24] + k[:24, 24:] @ back
    stress = [c @ (shapes(2 * p - 1) @ np.vstack([np.eye(24), back])) for p in CORNERS]
    return (ke + ke.T) / 2, np.array(stress)


KE, STRESS = brick()


def cubes(m, grid):
    """True where the middle of a cube lies inside the solid; and the corner of the first cube."""
    b = np.array(m.bounding_box())
    lo = b[:3] - 1e-6
    nx, ny, nz = np.maximum(np.ceil((b[3:] - lo) / grid - 0.25).astype(int), 1)
    full = np.zeros((nx, ny, nz), bool)
    for k in range(nz):
        a = np.zeros((ny, nx), bool)
        for p in m.slice(lo[2] + (k + 0.5) * grid).to_polygons():
            q = [((x - lo[0]) / grid - 0.5, (y - lo[1]) / grid - 0.5) for x, y in p]
            if len(q) > 2:
                im = Image.new("1", (int(nx), int(ny)))
                ImageDraw.Draw(im).polygon(q, fill=1)
                a ^= np.array(im)
        full[:, :, k] = a.T
    return full, lo


class Part:
    def __init__(self, solid, grid=1.0, material=PETG, cells=None):
        self.h, self.mat = grid, material
        self.full, self.lo = cells if cells else cubes(solid, grid)
        self.cell = np.argwhere(self.full)
        n = np.array(self.full.shape) + 1
        code = lambda c: (c[..., 0] * n[1] + c[..., 1]) * n[2] + c[..., 2]
        ids = code(self.cell[:, None] + CORNERS[None])
        self.used, inv = np.unique(ids, return_inverse=True)
        self.node = inv.reshape(ids.shape)
        self.at = np.stack([self.used // (n[1] * n[2]), self.used // n[2] % n[1], self.used % n[2]], 1) * grid + self.lo
        self.dof = (3 * self.node[:, :, None] + np.arange(3)).reshape(len(self.cell), 24)

    def box(self, lo, hi):
        """Nodes inside a box, mm."""
        return ((self.at >= np.array(lo) - 1e-3) & (self.at <= np.array(hi) + 1e-3)).all(1)

    def solve(self, held, forces=(), g=None, density=1.27e-6, tol=1e-5):
        """held: nodes that can't move. forces: [(nodes, (Fx, Fy, Fz) in N)]. g: acceleration in units of gravity.
        Gives (largest movement in mm, stress of every cube in MPa, movement of every node)."""
        n = 3 * len(self.at)
        f = np.zeros((len(self.at), 3))
        for nodes, force in forces:
            assert nodes.any(), "no material where the force acts"
            f[nodes] += np.array(force, float) / nodes.sum()
        if g is not None:
            np.add.at(f, self.node.ravel(), np.array(g, float) * G * density * self.h ** 3 / 8)
        assert held.any(), "nothing holds the part"
        free = np.flatnonzero(np.repeat(~held, 3))
        k = self.mat["E"] * self.h * KE
        d = self.dof.astype(np.int32)
        A = coo_matrix((np.tile(k.ravel(), len(d)), (np.repeat(d, 24, 1).ravel(), np.tile(d, (1, 24)).ravel())), shape=(n, n)).tocsr()[free][:, free]
        # the ways a body can move without bending; the solver's coarse levels are built on these
        x, whole = self.at - self.at.mean(0), np.zeros((n, 6))
        for i in range(3):
            whole[i::3, i] = 1
        for col, i, j in ((3, 0, 1), (4, 1, 2), (5, 2, 0)):
            whole[i::3, col], whole[j::3, col] = -x[:, j], x[:, i]
        levels = pyamg.smoothed_aggregation_solver(A.tobsr((3, 3)), B=whole[free], smooth="jacobi", max_coarse=500)
        u, steps = np.zeros(n), []
        u[free] = levels.solve(f.ravel()[free], tol=tol, accel="cg", maxiter=400, residuals=steps)
        if steps[-1] > 10 * tol * steps[0]:
            raise RuntimeError("did not settle: is part of it loose?")
        s = np.einsum("pij,ej->epi", STRESS, u[self.dof]) * self.mat["E"] / self.h
        x, y, z, xy, yz, zx = np.moveaxis(s, 2, 0)
        mises = np.sqrt(((x - y) ** 2 + (y - z) ** 2 + (z - x) ** 2) / 2 + 3 * (xy ** 2 + yz ** 2 + zx ** 2)).max(1)
        move = u.reshape(-1, 3)
        return np.linalg.norm(move, axis=1).max(), mises, move

    def worst(self, mises, away=(), count=4):
        """Stress that all but the few hottest cubes stay under, and where it is. A single cube at a
        sharp inner corner is not a real stress. away: nodes (held or loaded) whose cubes don't count."""
        ok = np.ones(len(mises), bool)
        for nodes in away:
            ok &= ~nodes[self.node].any(1)
        i = np.flatnonzero(ok)[np.argsort(-mises[ok])[min(count, ok.sum() - 1)]]
        return mises[i], (self.cell[i] + 0.5) * self.h + self.lo


def beam_test():
    """40 x 6 x t mm strip, held at one end, 1 N at the other."""
    for t, grid in ((2, 1.0), (2, 2.0), (3, 1.0)):
        full = np.ones((int(40 / grid), int(6 / grid), int(t / grid)), bool)
        p = Part(None, grid, cells=(full, np.zeros(3)))
        end = p.box((40, 0, 0), (40, 6, t))
        move, mises, _ = p.solve(p.box((0, 0, 0), (0, 6, t)), [(end, (0, 0, -1))])
        inertia = 6 * t ** 3 / 12
        want = 40 ** 3 / 3 / p.mat["E"] / inertia
        mid = (p.cell[:, 0] + 0.5) * grid
        got = mises[abs(mid - 20) <= grid / 2].max()
        print(f"  {t} mm thick, {grid} mm cubes: bends {move:.3f} mm (by hand {want:.3f}), stress in the middle {got:.2f} MPa (by hand {20 * t / 2 / inertia:.2f})")
        assert abs(move / want - 1) < 0.08


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("--test", action="store_true")
    a.parse_args()
    beam_test()
