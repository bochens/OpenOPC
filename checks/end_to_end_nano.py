"""OpenOPC Nano, end to end: known air in, the PM values of its firmware out.

    python end_to_end_nano.py [--stray 0.07]

1. Scatter of each particle: the optics of the shared size test (sizing/), traced past Nano's drawn parts.
2. Amplifier, filters, noise and converters: the values of Nano's schematic (nano/analysis/counting_test.py).
3. Counting, sizing and mass: the firmware's own C code, compiled here.
4. Losses on the way in: the airflow simulation of the brass nozzle, and particles that settle in the level inlet. This part
   is worked out here (settle), not taken from the firmware, so a wrong correction there would show.
Particles come one at a time, so overlaps are left out.
"""
import argparse
import ctypes
import importlib
import pathlib
import sys
import types
from multiprocessing import Pool

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE / "sizing"), str(HERE.parent / "nano/firmware/tests")]
sys.modules["nano_model"] = types.SimpleNamespace(PSL=None, SPEED=None)            # the design's own optics are not used
import chain_test as chain  # noqa: E402
import common as C  # noqa: E402
import sizing  # noqa: E402

ins = importlib.import_module("instruments.nano").ins
SIZES = np.geomspace(0.25, 24, 56)
AERO = C.DENSITY**0.5
FASTER = ((1, 2.5, 5, 10), (1.0, 1.04, 1.17, 1.54))                                # air-equivalent um, airflow simulation
NOZZLE = ((5, 10, 20, 40), (0.927, 0.888, 0.669, 0.287))                           # the same
INLET = ((23.6, 15.0, 3.12), (2.6, 1.0, 1.0))                                      # mm above the light, radius: cone and brass channel


def settle(um, n=20000):
    """Share of particles of this air-equivalent size that cross the level inlet without falling onto its floor."""
    slip = 1 + 0.066 / um * (2.34 + 1.05 * np.exp(-0.39 * um / 0.066))
    fall = (um * 1e-6)**2 * 1000 * 9.81 * slip / 18 / 1.81e-5 * 1e3                 # mm/s
    rng = np.random.default_rng(1)
    a, t = np.sqrt(1 - np.sqrt(1 - rng.random(n))), 2 * np.pi * rng.random(n)       # as many particles as air, laminar flow
    x, y, left = a * np.cos(t), a * np.sin(t), np.ones(n, bool)
    dz = 0.02
    for z in np.arange(INLET[0][0], INLET[0][-1], -dz):
        r = np.interp(z, INLET[0][::-1], INLET[1][::-1])
        speed = 2 * ins.flow * 1e3 / (np.pi * r * r) * np.maximum(1 - x * x - y * y, 1e-3)
        y = np.where(left, y - fall * dz / speed / r, y)
        left &= x * x + y * y < 1
    return left.mean()


def at(points, um):
    return np.interp(np.log(um), np.log(points[0]), points[1])


def one(job):
    """600 equal particles. Mass that the firmware reports per particle, for PM1, PM2.5 and PM10."""
    table, j, stray = job
    ct, d, rng = chain.ct, SIZES[j], np.random.default_rng(j + 7)
    t = ct.SETTLE + 500 + 1500 * np.arange(600)
    t = t[t < ct.N - 600]
    v = sizing.draw_speeds(ins, rng.random(len(t))) * at(FASTER, d * AERO)
    g = np.interp(np.log(d), np.log(C.GRID), np.arange(len(C.GRID)))
    i, spot = int(g), rng.integers(0, table.shape[1], len(t))
    amps = np.exp((1 - g + i) * np.log(table[i, spot]) + (g - i) * np.log(table[i + 1, spot]))
    current = np.zeros(ct.N * ct.OVER)
    for t0, a, speed in zip(t * ct.OVER, amps, v):
        s = ins.lasers[0]["thick_um"] / 2 / speed * ct.OVER
        x = np.arange(int(t0 - 6 * s), int(t0 + 6 * s) + 2)
        current[x] += a * np.exp(-0.5 * ((x - t0) / s)**2)
    hi, lo = ct.converters(current, stray * 1e-6 * 0.42, rng)
    chain.last["kind"] = chain.AIR
    _, start, *_ = chain.find(hi, lo)
    um, pm = chain.last["um"][start > ct.SETTLE - 200].astype(np.float32), np.zeros(3, np.float32)
    ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    chain.LIB.chain_mass(ptr(um), len(um), ctypes.c_float(C.DENSITY), ptr(pm))
    return pm / len(t), len(um) / len(t), float(np.median(um)) if len(um) else 0.0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--stray", type=float, default=0.07, help="stray light on the photodiode, uW")
    o = ap.parse_args()
    chain.ct.find = chain.find
    op = sizing.Optics(ins)
    tables = {k: op.table(f, C.GRID)[0][:, 0] for k, f in C.PARTICLES.items() if k in {kind for _, kind in C.AIR.values()}}
    with Pool() as pool:
        out = pool.map(one, [(t, j, o.stray) for t in tables.values() for j in range(len(SIZES))], chunksize=4)
        aero = np.geomspace(0.5, 30, 24)
        settled = np.array(pool.map(settle, aero))
    out = {k: out[n * len(SIZES):(n + 1) * len(SIZES)] for n, k in enumerate(tables)}
    print(f"Stray light {o.stray} uW. Outdoor particles, true size: counted, size read")
    print("  " + ", ".join(f"{SIZES[j]:.2f}: {100 * n:.0f}% {um:.2f}" for j, (_, n, um) in enumerate(out["outdoor"]) if j % 5 == 0))
    print("Share that reaches the light with the inlet level, air-equivalent size: "
          + ", ".join(f"{a} um {100 * at((aero, settled), a) * at(NOZZLE, a):.0f}%" for a in (1, 2.5, 5, 7, 10)))
    print("\nug/m3, true and reported")
    fine = np.geomspace(0.05, 40, 3000)
    for air, (groups, kind) in C.AIR.items():
        n = sum(k * np.exp(-0.5 * (np.log(fine / m) / np.log(s))**2) / np.log(s) for k, m, s in groups) / np.sqrt(2 * np.pi) * np.gradient(np.log(fine))
        told = np.array([m for m, _, _ in out[kind]])
        for way, share in (("up", 1), ("level", at((aero, settled), fine * AERO))):
            text = []
            for c, cut in enumerate(C.PM):
                true = (n * C.pm(fine, cut)).sum()
                got = (n * share * at(NOZZLE, fine * AERO) * np.interp(np.log(fine), np.log(SIZES), told[:, c], left=0)).sum()
                text.append(f"PM{cut} {true:6.2f} {got:6.2f} ({100 * (got / true - 1):+.0f}%)")
            print(f"  {air:23s} inlet {way:6s} " + "   ".join(text))
