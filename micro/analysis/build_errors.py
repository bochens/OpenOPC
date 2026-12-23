"""What happens to OpenOPC Micro's size range when printed and glued parts sit a little out of place?

    python build_errors.py

Every build draws random errors inside the limits below, with an even chance over the whole range. The light is followed from
where the simulated air stream really is (air_stream.csv) by the mirror, and straight, to the photodiode's chip. Then the
size error, the sizes told apart and the smallest size are worked out with the shared sizing test.
"""
import copy
import csv
import math
import multiprocessing as mp

import numpy as np

import paths
import common as C
import micro as M
import scatter as S
import sizing as Z

LOOSE = dict(            # plus or minus
    ring_height=0.20,    # mm, printed ring the mirror rests on, along the mirror's axis
    ring_side=0.20,      # mm, the same, sideways, both ways
    ring_tilt=0.5,       # degrees, ring not square to the block, both ways
    chip_side=0.35,      # mm, photodiode on its board and board in its screw holes, both ways
    chip_depth=0.20,     # mm, board against its gasket
    beam_side=0.25,      # mm, light sheet's middle against the slot, along the mirror's axis
    beam_height=0.30,    # mm, light sheet's height against the mirror's axis
    slot_side=0.15,      # mm, slot against the block
    radius=0.10,         # mm, half a percent of the mirror's radius
)
CAREFUL = dict(LOOSE, ring_side=0.12, ring_height=0.15, chip_side=0.25, beam_side=0.10, slot_side=0.12)
TWICE = {"ring_side": ("ring_side", "ring_x"), "ring_tilt": ("ring_tilt", "tilt_x"), "chip_side": ("chip_side", "chip_x")}
ORDER = ["ring_height", "ring_side", "ring_tilt", "chip_side", "chip_depth", "beam_side", "beam_height", "slot_side", "radius"]
KEYS = [(k, lim) for lim in ORDER for k in TWICE.get(lim, (lim,))]
SEAT, HALF = 11.95, 1.325                              # mm, radius of the mirror's ring; half side of the chip
DIRS = S.sphere(24000)
SIZES = (0.5, 1.0, 2.5, 5.0, 10.0)


def stream(across=5, along=6):
    """Places that each stand for the same share of the simulated particles."""
    x, y, _, w = np.array(list(csv.reader(open(paths.ROOT / "micro/analysis/air_stream.csv")))[1:], float).T

    def even(v, n):
        o = np.argsort(v)
        c = np.cumsum(w[o])
        return np.interp((np.arange(n) + 0.5) / n, (c - w[o] / 2) / c[-1], v[o])

    return np.array([(i, j, 0.0) for i in even(x, along) for j in even(y, across)])


def sees(d, at, e):
    p = np.tile(at + [0, e["slot_side"], e["beam_height"]], (len(d), 1)).astype(float)
    radius = M.RADIUS + e["radius"]
    ring = np.array([e["ring_x"], -M.MIRROR + M.RADIUS - math.sqrt(M.RADIUS**2 - SEAT**2) + e["ring_height"], e["ring_side"]])
    axis = np.array([math.sin(math.radians(e["tilt_x"])), 1.0, math.sin(math.radians(e["ring_tilt"]))])
    c = ring + axis / np.linalg.norm(axis) * math.sqrt(radius**2 - SEAT**2)        # middle of the mirror's ball
    v = p - c
    b = (v * d).sum(1)
    h = p + (-b + np.sqrt(b * b - (v**2).sum(1) + radius**2))[:, None] * d
    normal = (c - h) / radius
    r = d - 2 * (d * normal).sum(1)[:, None] * normal
    y = M.CHIP + e["chip_depth"]
    land = h + ((y - h[:, 1]) / np.maximum(r[:, 1], 1e-6))[:, None] * r

    def on(q):
        return (abs(q[:, 0] - e["chip_x"]) < HALF) & (abs(q[:, 2] - e["chip_side"]) < HALF)

    ok = (np.hypot(h[:, 0], h[:, 2]) < M.OPEN) & (h[:, 1] < c[1]) & (r[:, 1] > 0) & on(land)
    i = np.where(ok)[0]
    ok[i] &= ~M.blocked(p[i], h[i]) & ~M.blocked(h[i], land[i])
    straight = p + ((y - p[:, 1]) / np.maximum(d[:, 1], 1e-6))[:, None] * d
    return M.WINDOW * (M.REFLECT * ok + ((d[:, 1] > 0) & on(straight)))


def build(job):
    """Worst ratio of two sizes told apart, worst size error and smallest size, for one random build."""
    seed, limit = job
    rng = np.random.default_rng(seed)
    e = {k: rng.uniform(-limit[lim], limit[lim]) for k, lim in KEYS}
    ins = copy.copy(M.ins)
    ins.detectors = [dict(M.ins.detectors[0], sees=lambda d, at: sees(d, at, e))]
    Z.DIRS, C.places = DIRS, lambda *a: stream()
    op = Z.Optics(ins)
    half = ins.lasers[0]["across_mm"]
    shift = np.exp(-2 * ((op.at[:, 1] + e["slot_side"] - e["beam_side"]) / half)**2) / np.exp(-2 * (op.at[:, 1] / half)**2)
    centred = op.bright
    op.bright = lambda j: centred(j) * shift
    table = {k: op.table(C.PARTICLES[k], C.GRID)[0] for k in ("outdoor", "calibration spheres")}
    run = Z.Run(op, {k: table.get(k, table["outdoor"]) for k in C.PARTICLES}, C.CASES["expected"], np.random.default_rng(1))
    error = [run.error("outdoor", d) for d in SIZES]
    return max(run.apart(d) or 9 for d in SIZES), max(abs(x[0]) for x in error if x), run.smallest("outdoor")


if __name__ == "__main__":
    n = 16
    with mp.Pool() as pool:
        for name, limit in (("careful", CAREFUL), ("loose", LOOSE)):
            print(f"{name}: " + ", ".join(f"{k} {v}" for k, v in limit.items()))
            r = np.array(pool.map(build, [(100 + s, limit) for s in range(n)], chunksize=1))
            for c, what in enumerate(("two sizes told apart from this ratio", "largest size error", "smallest size, um")):
                print("    %-38s middle %.3f, 1 in 10 above %.3f, worst %.3f" % (what, *np.percentile(r[:, c], [50, 90, 100])))
            print("    keep both rules (1.6 and 0.2): %d of %d builds" % (((r[:, 0] <= 1.6) & (r[:, 1] <= 0.2)).sum(), n), flush=True)
