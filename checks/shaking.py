"""Does the pump shake the optics?

    python shaking.py light --step FILE               # also trio, micro, nano
    python shaking.py light --step FILE --file       # also files the result
    python shaking.py --test                          # a beam and a sprung weight with known answers

The whole drawing is cut into small elastic bricks, every part with its own stiffness and weight, and
stands on its rubber feet. Parts that touch count as glued. Each pump is a rigid weight on springs:
its mount and its hoses. The pump shakes by an assumed amount at every speed, and the script gives the
movement of each optical part, by itself and against the others.
"""
import argparse
import importlib
import re

import numpy as np
import pypardiso
from scipy.ndimage import label
from scipy.sparse import coo_matrix, triu

from strength import CORNERS, KE

# stiffness MPa, weight g/cm3, loss factor (share of the energy lost in each swing, over 2 pi)
MATERIALS = dict(petg=(1600, 1.27, 0.03), resin=(2000, 1.18, 0.04), tpu=(30, 1.2, 0.15), aluminium=(68900, 2.70, 0.01), steel=(193000, 7.9, 0.01),
                 brass=(97000, 8.5, 0.01), glass=(80000, 2.5, 0.01), board=(18000, 2.2, 0.03), rubber=(6, 1.2, 0.15), silicone=(3, 1.15, 0.1),
                 putty=(1, 2.5, 0.2), foam=(0.5, 0.2, 0.2), plastic=(1500, 0.9, 0.04), nylon=(2500, 1.14, 0.03))


def turn(r):
    """Movement of points r (n x 3) for one mm of shift and one radian of turn: n x 3 x 6."""
    x, y, z = r.T
    o = np.zeros(len(r))
    return np.stack([np.tile(np.eye(3)[:, i], (len(r), 1)) for i in range(3)] +
                    [np.stack([o, -z, y], 1), np.stack([z, o, -x], 1), np.stack([-y, x, o], 1)], 2)


def fill(m, lo, grid):
    """Bricks of one part on the grid shared by all parts, so that parts that touch also touch as bricks."""
    b = np.array(m.bounding_box())
    at = np.floor((b[:3] - lo) / grid).astype(int)
    nx, ny, nz = np.ceil((b[3:] - lo) / grid).astype(int) - at + 1
    full, start = np.zeros((nx, ny, nz), bool), lo + at * grid
    for k in range(nz):
        flips = np.zeros((nx + 1, ny), np.int32)
        for p in m.slice(start[2] + (k + 0.5) * grid).to_polygons():
            q = (np.array(p) - start[:2]) / grid - 0.5     # middles of bricks are whole numbers now
            for (x0, y0), (x1, y1) in zip(q, np.roll(q, -1, 0)):
                rows = np.arange(np.ceil(min(y0, y1)), np.ceil(max(y0, y1))).astype(int)
                if len(rows):
                    x = x0 + (rows - y0) * (x1 - x0) / (y1 - y0)
                    np.add.at(flips, (np.clip(np.ceil(x).astype(int), 0, nx), np.clip(rows, 0, ny - 1)), 1)
        full[:, :, k] = np.cumsum(flips, 0)[:nx] % 2 == 1
    return full, at


class Body:
    """The whole instrument in bricks. Units: N, mm, tonne, s."""

    def __init__(self, parts, rules, grid):
        self.h = grid
        lo = np.min([np.array(m.bounding_box())[:3] for m in parts.values()], 0)
        hi = np.max([np.array(m.bounding_box())[3:] for m in parts.values()], 0)
        lo = np.floor(lo / grid) * grid
        self.lo, shape = lo, np.ceil((hi - lo) / grid).astype(int) + 2
        owner = np.full(shape, -1, np.int32)
        self.names, mats = [], []
        for name, m in parts.items():
            mat = next((k for pattern, k in rules if re.search(pattern, name)), None)
            assert mat, f"no material for {name}"
            if mat == "skip":
                continue
            full, at = fill(m, lo, grid)
            box = owner[tuple(slice(i, i + s) for i, s in zip(at, full.shape))]
            box[full & (box < 0)] = len(self.names)
            self.names.append(name)
            mats.append(mat)
        cell = np.argwhere(owner >= 0)
        self.part = owner[tuple(cell.T)]
        n = np.array(shape) + 1
        ids = ((cell[:, None] + CORNERS)[..., 0] * n[1] + (cell[:, None] + CORNERS)[..., 1]) * n[2] + (cell[:, None] + CORNERS)[..., 2]
        used, inv = np.unique(ids, return_inverse=True)
        node = inv.reshape(ids.shape)
        # only bricks that share a whole face hold each other. The rest is left out and named, so that nothing is lost silently
        lab, _ = label(owner >= 0)
        lab = lab[tuple(cell.T)]
        main = lab == np.bincount(lab).argmax()
        kept = np.bincount(self.part[main], minlength=len(self.names)) / np.maximum(np.bincount(self.part, minlength=len(self.names)), 1)
        self.loose = [f"{a} ({100 * (1 - b):.0f}%)" for a, b in zip(self.names, kept) if b < 0.98]
        self.part, node = self.part[main], node[main]
        keep, inv = np.unique(node, return_inverse=True)
        self.node, used = inv.reshape(node.shape), used[keep]
        self.at = np.stack([used // (n[1] * n[2]), used // n[2] % n[1], used % n[2]], 1) * grid + lo
        self.mats = np.array(mats)[self.part]
        self.dof = (3 * self.node[:, :, None] + np.arange(3)).reshape(len(self.node), 24).astype(np.int32)
        e = np.array([MATERIALS[m][0] for m in self.mats])
        w = np.array([MATERIALS[m][1] for m in self.mats]) * 1e-9 * grid**3
        self.k_cell, self.mass = e * grid, np.zeros(len(self.at))
        np.add.at(self.mass, self.node.ravel(), np.repeat(w / 8, 8))

    def nodes(self, *patterns, box=None):
        ok = np.zeros(len(self.at), bool)
        for i, n in enumerate(self.names):
            if any(re.search(p, n) for p in patterns):
                ok[self.node[self.part == i].ravel()] = True
        if box is not None:
            ok &= ((self.at >= np.array(box[0]) - 1e-3) & (self.at <= np.array(box[1]) + 1e-3)).all(1)
        return np.flatnonzero(ok)

    def rigid(self, nodes, about):
        """Matrix that turns the movement of all nodes into shift and turn of this group, about a point."""
        assert len(nodes) > 3, "too few nodes"
        t = turn(self.at[nodes] - np.array(about)).reshape(-1, 6)
        p = np.linalg.pinv(t)
        cols = (3 * nodes[:, None] + np.arange(3)).ravel()
        return coo_matrix((p.ravel(), (np.repeat(np.arange(6), len(cols)), np.tile(cols, 6))), shape=(6, 3 * len(self.at))).tocsr()

    def reduce(self, held, ways, rounds=7):
        """A small copy that moves as the whole does, for forces that enter through `ways`, up to about 1 kHz."""
        n = 3 * len(self.at)
        fixed = np.zeros(n, bool)
        fixed[(3 * held[:, None] + np.arange(3)).ravel()] = True
        free = np.flatnonzero(~fixed)
        back = np.full(n, -1)
        back[free] = np.arange(len(free))
        r, c = np.repeat(self.dof, 24, 1).ravel(), np.tile(self.dof, (1, 24)).ravel()
        v = (self.k_cell[:, None] * KE.ravel()).ravel()
        ok = (back[r] >= 0) & (back[c] >= 0)
        A = coo_matrix((v[ok], (back[r[ok]], back[c[ok]])), shape=(len(free),) * 2).tocsr()
        A = triu(A, format="csr")
        del r, c, v, ok
        m = np.repeat(self.mass, 3)[free]
        solver = pypardiso.PyPardisoSolver(mtype=2)          # symmetric, so only the upper half is kept
        solver.factorize(A)
        load = np.hstack([w.T.toarray()[free] for w in ways])
        basis = np.zeros((len(free), 0))
        for _ in range(rounds):
            new = solver.solve(A, np.asfortranarray(load))
            new = new.reshape(len(free), -1)
            for _ in range(2):
                new = new - basis @ (basis.T @ (m[:, None] * new))
            s, q = np.linalg.eigh(new.T @ (m[:, None] * new))
            new = new @ q[:, s > 1e-10 * s.max()] / np.sqrt(s[s > 1e-10 * s.max()])
            basis = np.hstack([basis, new])
            load = m[:, None] * new
        solver.free_memory(everything=True)
        self.V = np.zeros((n, basis.shape[1]))
        self.V[free] = basis
        self.k = {}
        for mat in sorted(set(self.mats)):
            total, idx = 0, np.flatnonzero(self.mats == mat)
            for part in np.array_split(idx, max(1, len(idx) // 20000)):
                u = self.V[self.dof[part]]
                total = total + np.einsum("eia,ij,ejb,e->ab", u, KE, u, self.k_cell[part], optimize=True)
            self.k[mat] = total
        self.m = self.V.T @ (np.repeat(self.mass, 3)[:, None] * self.V)
        return self

    def stiffness(self, soften=1.0):
        return sum(k * (1 + 1j * MATERIALS[m][2]) * (soften if m in ("petg", "resin", "plastic") else 1) for m, k in self.k.items())

    def tones(self, soften=1.0):
        """Own frequencies in Hz."""
        from scipy.linalg import eigh
        return np.sqrt(np.maximum(eigh(self.stiffness(soften).real, self.m, eigvals_only=True), 0)) / 2 / np.pi


def pad(size, e, loss, shape_factor=True):
    """Springs of a rubber or foam block (x, y, z in mm, squeezed along z), stiffness e in MPa."""
    a, b, t = size
    s = a * b / (2 * (a + b) * t)
    ez, g = e * (1 + 2 * s**2 if shape_factor else 1), e / 3
    k = np.array([g * a * b, g * a * b, ez * a * b, ez * a * b**3 / 12, ez * b * a**3 / 12, g * a * b * (a * a + b * b) / 12]) / t
    return np.diag(k) * (1 + 1j * loss)


def carry(r):
    """Shift and turn at a place r away from the centre, for a rigid body."""
    return np.vstack([turn(np.array([r], float))[0], np.hstack([np.zeros((3, 3)), np.eye(3)])])


def pump_mass(grams, size):
    x, y, z = size
    m = grams * 1e-6
    return np.diag([m, m, m, m * (y * y + z * z) / 12, m * (x * x + z * z) / 12, m * (x * x + y * y) / 12])


def response(body, outs, pumps, hz, soften=1.0, stiffen=lambda f: 1.0):
    """Movement of every output and pump for one N along x, y and z on each pushed spot: {name: (hz, 6, spot, 3)}.
    A pump is pushed in its middle, or at the places in its "pushed" list if one weight holds several pumps."""
    K0 = body.stiffness(soften)
    n, p = len(K0), len(pumps)
    spots = [(j, r) for j, q in enumerate(pumps) for r in q.get("pushed", [(0, 0, 0)])]
    got = {k: np.zeros((len(hz), 6, len(spots), 3), complex) for k in [*outs, *[f"pump {i + 1}" for i in range(p)]]}
    seat = [[(w, carry(r), k) for w, r, k in q["links"]] for q in pumps]
    for i, f in enumerate(hz):
        w2 = (2 * np.pi * f) ** 2
        big = np.zeros((n + 6 * p,) * 2, complex)
        big[:n, :n] = K0 - w2 * body.m
        for j, q in enumerate(pumps):
            s = slice(n + 6 * j, n + 6 * j + 6)
            big[s, s] += -w2 * q["mass"]
            for way, c, k in seat[j]:
                k = k * stiffen(f)
                big[s, s] += c.T @ k @ c
                big[s, :n] -= c.T @ k @ way
                big[:n, s] -= way.T @ k @ c
                big[:n, :n] += way.T @ k @ way
        rhs = np.zeros((n + 6 * p, 3 * len(spots)))
        for c, (j, r) in enumerate(spots):
            rhs[n + 6 * j:n + 6 * j + 6, 3 * c:3 * c + 3] = carry(r).T[:, :3]
        u = np.linalg.solve(big, rhs)
        for name, way in outs.items():
            got[name][i] = (way @ u[:n]).reshape(6, len(spots), 3)
        for j in range(p):
            got[f"pump {j + 1}"][i] = u[n + 6 * j:n + 6 * j + 6].reshape(6, len(spots), 3)
    return got


def push(grams, speed, hz):
    """Force in N that would shake the pump at `speed` mm/s if it hung free."""
    return grams * 1e-6 * 2 * np.pi * hz * speed


O = (0, 0, 0)
FREE_SPEED = 5.0                       # mm/s, assumed: how fast a pump or fan would shake if it hung free, at every speed
SORBOTHANE = (1.37, 0.65)              # MPa and loss factor at 50 Hz, 50 Shore OO, maker's table at 15% squeeze
firmer = lambda f: (max(f, 5) / 50) ** 0.35                    # it gets stiffer with speed; fitted to the maker's 5 to 50 Hz


def soft(grams, hz, arm=12.0):
    """A soft mount on which a pump of this weight would swing at `hz`."""
    k = grams * 1e-6 * (2 * np.pi * hz) ** 2
    return np.diag([k, k, k, k * arm**2, k * arm**2, k * arm**2]) * (1 + 0.2j)


class Light:
    """Light along x through a lens at x = -50, air along z, mirror toward +y, all lines cross at the origin."""
    limits = {"Light sheet against the air, up and down": 5, "Light sheet against the air, sideways": 5, "Picture on the photodiode": 20}
    why = "5 um sideways changes a signal by less than 1%, 20 um is a tenth of the spare room on the photodiode"

    def patches(b):
        n = b.nodes
        outs = dict(laser=b.rigid(n("Laser module"), O), lens=b.rigid(n("Cylindrical lens"), (-50, 0, 0)), nozzle=b.rigid(n("Inlet nozzle"), O),
                    mirror=b.rigid(n("Concave mirror"), (0, 14, 0)), detector=b.rigid(n("^Detector board$"), (0, -17, 0)))
        seats = dict(floor=b.rigid(n("^Base$", box=((13, 26, -42), (52, 45, -35))), (17, 35.5, -38)), deck=b.rigid(n("Pump deck"), (17, 35.5, 17.3)),
                     manifold=b.rigid(n("^Air manifold$", box=((-12, 24, -26), (0, 47, 8))), (-5, 35.5, -8.5)))
        return outs, seats

    def cases(s):
        # both pumps, spacer and link are one weight, with its middle at (30, 35.5, -8.5)
        def mount(foam, hose, wire=0.05):
            f = lambda side, side2, t: pad((side, side2, t), foam, 0.3, False)
            links = [(s["floor"], (-13, 0, -21.5), f(12, 6, 7.6)), (s["floor"], (12, 0, -20), f(18, 8, 7.6)), (s["deck"], (-13, 0, 21.5), f(10, 5, 4.6)), (s["deck"], (12, 0, 20), f(10, 6, 6.1))]
            k = np.diag([1.5 * hose, 0.2 * hose + wire, 0.2 * hose + wire, 1, 1, 1]) * (1 + 0.1j)
            return [dict(mass=pump_mass(65, (46, 20, 43)), links=links + [(s["manifold"], (-28, -7, -11.5), k), (s["manifold"], (-28, 7, 11.5), k)], pushed=[(0, 0, -11.5), (0, 0, 11.5)])]
        return {"Two pumps on soft foam, foam at its softest": (30, mount(0.03, 1), None), "Two pumps on soft foam, foam at its stiffest": (30, mount(0.06, 1), None),
                "Two pumps on foam that has set hard, hoses 5 times stiffer": (30, mount(0.3, 5), None)}

    def moves(u):
        m, n, d, m2 = u["mirror"], u["nozzle"], u["detector"], 2.2                  # the picture is 2.2 times larger than the object
        return {"Light sheet against the air, up and down": [u["lens"][:, 2] - 50 * u["laser"][:, 4] - n[:, 2]], "Light sheet against the air, sideways": [u["laser"][:, 1] - n[:, 1]],
                "Picture on the photodiode": [(1 + m2) * m[:, 2] - m2 * n[:, 2] - d[:, 2] - 62 * m[:, 3], (1 + m2) * m[:, 0] - m2 * n[:, 0] - d[:, 0] + 62 * m[:, 5]]}


class Trio:
    """Three beams along x, folded by mirrors in the laser arm, one lens at x = -51 that sets the height of every sheet."""
    limits = {"Distance of the green and red sheets": 0.2, "Distance of the violet and red sheets": 0.2, "Sheets against the air, sideways": 5}
    why = "0.2 um is how well the sheet heights must be known for the flight time"

    def patches(b):
        n = b.nodes
        outs = {f"laser_{c}": b.rigid(n(f"^laser_{c}$", f"^lens_{c}$"), (-95, y, 0)) for c, y in (("green", 16), ("red", 0), ("violet", -16))}
        for m, at in dict(green1=(-76, 17, 0), green2=(-75, -7, 0), violet1=(-65, -17, 0), violet2=(-64, 7, 0)).items():
            outs[m] = b.rigid(n(f"^mirror_{m}$"), at)
        outs.update(nozzle=b.rigid(n("^nozzle$"), O), arm=b.rigid(n("^laser_arm$"), O))
        seats = dict(cradle=b.rigid(n("^pump_cradle$"), (-56, -41, -40)), clip=b.rigid(n("^base$", box=((-88, -56, -60), (-72, -26, -44))), (-80, -41, -45)))
        return outs, seats

    def cases(s):
        m, middle = pump_mass(130, (64, 26, 26)), (-72, -41, -23)
        gel = pad((29.8, 22, 2), 0.6, 0.2)                      # soft heat pad under the motor, stiffness assumed
        clip = pad((13.6, 28, 2), *SORBOTHANE) + pad((8, 8, 1.5), *SORBOTHANE)
        return {"Pump in its cradle, tie and clip tight": (130, [dict(mass=m, links=[(s["cradle"], (16, 0, -15), gel), (s["clip"], (-8, 0, -20), clip)])], firmer),
                "Pump bolted down hard": (130, [dict(mass=m, links=[(s["cradle"], (16, 0, -15), gel * 50)])], None)}

    def moves(u):
        h, up = 2**-0.5, {}
        for c, faces in dict(green=((-h, -h), (h, h)), red=(), violet=((-h, h), (h, -h))).items():
            angle, way = -u[f"laser_{c}"][:, 4], np.array([1.0, 0])
            for k, q in enumerate(np.array(faces).reshape(-1, 2), 1):          # a mirror that tips turns the beam by twice as much
                t = u[f"{c}{k}"]
                angle = angle - 2 * (q @ way) * (t[:, 3] * q[1] - t[:, 4] * q[0])
                way = way - 2 * (q @ way) * q
            up[c] = 51 * angle
        return {"Distance of the green and red sheets": [up["green"] - up["red"]], "Distance of the violet and red sheets": [up["violet"] - up["red"]],
                "Sheets against the air, sideways": [u["arm"][:, 1] - u["nozzle"][:, 1]]}


class Fan:
    """Nano and Micro: the fan is part of the glued model and pushes on it directly. The module is screwed to something heavy."""
    limits = {"Light sheet against the air, up and down": 5, "Light sheet against the air, sideways": 5, "Sensor against the air": 20}
    why = Light.why

    @classmethod
    def patches(k, b):
        outs = {}
        for a, (p, at) in k.parts.items():
            here = b.nodes(p)
            if not len(here):                          # a chip drawn as part of its circuit board
                here = b.nodes("^pcb$", box=(np.array(at) - 2, np.array(at) + 2))
            outs[a] = b.rigid(here, at)
        return outs, dict(fan=b.rigid(b.nodes(k.fan[0]), k.fan[1]))

    @classmethod
    def cases(k, s):
        return {"Fan as drawn": (k.fan[2], [dict(mass=np.eye(6) * 1e-12, links=[(s["fan"], O, np.eye(6) * 1e6)])], None)}

    @classmethod
    def moves(k, u):
        n = u["nozzle"]
        out = {"Light sheet against the air, up and down": [u["lens"][:, 2] - k.focus * u["laser"][:, 4] - n[:, 2]], "Light sheet against the air, sideways": [u["laser"][:, 1] - n[:, 1]],
               "Sensor against the air": [u["sensor"][:, 2] - n[:, 2]]}
        if "mirror" in u:
            out["Sensor against the air"].append(u["mirror"][:, 3] * 40)
        return out


class Nano(Fan):
    focus, fan, held = 5, ("^Fan$", (-17, 0, 13), 2.5), ("insert",)
    parts = dict(laser=("Laser in", O), lens=("Glass rod", (-5, 0, 0)), nozzle=("Brass", O), sensor=("^Photodiode BPW", (0, 3.5, 0)))


class Micro(Fan):
    focus, fan, held = 33, ("Blower", (-56, -20, 0), 9), ("insert #4", "insert #5", "insert #6")
    parts = dict(laser=("Laser holder", O), lens=("Cylindrical", (-33, 0, 0)), nozzle=("Inlet slot", O), mirror=("Curved", (0, -14.5, 0)), sensor=("Detector board", (0, 5, 0)))


SETUPS = dict(light=(Light, 1.5), trio=(Trio, 1.5), micro=(Micro, 1.0), nano=(Nano, 0.6))
SLOW, FAST = (20, 200), (200, 1000)     # Hz: turning speeds and the first multiples, then higher multiples


def build(name, step, grid):
    from solid import manifolds
    plan = importlib.import_module("plans." + name)
    b = Body(manifolds(step)[0], plan.MATERIALS, grid)
    kind = SETUPS[name][0]
    if hasattr(kind, "held"):
        held = b.nodes(*(p + "$" for p in kind.held)) if name == "micro" else b.nodes(*kind.held)
    else:
        held = b.nodes("[Ff]oot")
        held = held[b.at[held, 2] < b.at[:, 2].min() + 0.1]
    outs, seats = kind.patches(b)
    b.reduce(held, list(seats.values()), 6)
    return b, {k: w @ b.V for k, w in outs.items()}, {k: w @ b.V for k, w in seats.items()}


def study(name, step, grid=None):
    kind, usual = SETUPS[name]
    b, outs, seats = build(name, step, grid or usual)
    print(f"{name}: {len(b.node)} bricks of {b.h} mm, {b.mass.sum() * 1e6:.0f} g without pumps; left out, not joined: {', '.join(b.loose) or 'nothing'}")
    print("  own tones, Hz:", " ".join(f"{t:.0f}" for t in b.tones()[:8]))
    hz, rows = np.geomspace(20, 1000, 220), {}
    for case, (grams, pumps, stiffen) in kind.cases(seats).items():
        print(f"  {case}")
        for soften in (1.0, 0.6):                      # printed plastic as listed, and 40% softer: keep the worse
            u = response(b, outs, pumps, hz, soften, stiffen or (lambda f: 1.0))
            for what, parts in kind.moves(u).items():
                a = np.sqrt(sum((abs(v).sum(1) ** 2).sum(1) for v in parts)) * push(grams, FREE_SPEED, hz) * 1e3
                key = (case, what)
                rows[key] = np.maximum(rows[key], a) if key in rows else a
        for what in kind.limits:
            a = rows[case, what]
            s, f = (a[(hz >= lo) & (hz <= hi)].max() for lo, hi in (SLOW, FAST))
            print(f"    {what:44} up to 200 Hz {s:7.4f} um, 200 to 1000 Hz {f:7.4f} um   limit {kind.limits[what]}")
    return kind, hz, rows, b


def test():
    import manifold3d as m3
    bar = {"bar": m3.Manifold.cube((60, 6, 3)), "end": m3.Manifold.cube((6, 6, 3)).translate((60, 0, 0))}
    b = Body(bar, [("bar", "petg"), ("end", "petg")], 1.0)
    held = np.flatnonzero(b.at[:, 0] < 0.5)
    tip = b.rigid(b.nodes("end"), (63, 3, 1.5))
    b.reduce(held, [tip])
    want = 1.875**2 / 2 / np.pi * np.sqrt(1600 * 6 * 27 / 12 / (1.27e-9 * 18) / 66**4)
    print(f"  bar held at one end: {b.tones()[0]:.1f} Hz (by hand {want:.1f}), second {b.tones()[1]:.0f} Hz")
    assert abs(b.tones()[0] / want - 1) < 0.05
    k = 0.02
    pump = [dict(mass=pump_mass(1.0, (10, 10, 10)), links=[(tip @ b.V, (0, 0, 0), np.diag([k] * 3 + [10] * 3) * (1 + 0.1j))])]
    f = np.sqrt(k / 1e-6) / 2 / np.pi
    print(f"  weight on a soft spring: own tone {f:.1f} Hz")
    # force through the spring, one N on the weight, bar nearly still: k / |k - m w2|
    y = abs(response(b, {}, pump, [f * 5])["pump 1"][0, 1, 0, 1]) * k
    print(f"  at 5 times that tone {100 * y:.1f}% of the force gets through (by hand {100 / 24:.1f}%)")
    assert abs(y * 24 - 1) < 0.05


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("instrument", nargs="?", choices=SETUPS)
    a.add_argument("--step")
    a.add_argument("--grid", type=float)
    a.add_argument("--test", action="store_true")
    a = a.parse_args()
    if a.test:
        test()
    else:
        study(a.instrument, a.step or importlib.import_module("plans." + a.instrument).STEP_FILE, a.grid)
