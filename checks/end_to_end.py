"""OpenOPC Light, end to end: a known mix of particles in, the firmware's answer out.

    python end_to_end.py DETECTOR.net MAIN.net [--seconds 20]

1. Particle light: Mie scattering, traced through the drawn parts (light_signal.py).
2. Amplifier: gain, speed and noise from the schematics (amplifier.py).
3. Converter: 12 bits, 1 sample per us, both channels.
4. Counting: the firmware's own C code, compiled here.
Nothing here uses the size table's own numbers, so a wrong table would show.
"""
import argparse
import atexit
import ctypes
import math
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from multiprocessing import Pool

import numpy as np

from amplifier import base_for, response
from light_signal import WAIST, Optics, jet, signal
from netlist import read

HERE = pathlib.Path(__file__).resolve().parent
CORE = HERE.parent / "firmware/core"
STEP = HERE.parent / "light/cad/openopc_light.step"
BINS = 20                # as in firmware/core/sizing.h
FLOW, SPEED = 1.0, 1.0 / (math.pi * 0.04**2) / 100      # cm3/s, m/s in a 0.8 mm jet
GRID = np.geomspace(0.1, 12, 150)
N = 1 << 20
ENOB_NOISE = 0.8          # counts rms, STM32G4 converter at 1 MS/s (data sheet, typical)


def library():
    so = pathlib.Path(tempfile.mkdtemp(prefix="openopc_")) / "shim.so"
    atexit.register(shutil.rmtree, so.parent, True)
    src = [HERE / "shim.c", *(CORE / f"{n}.c" for n in ("detector", "sizing", "capture", "config", "response_table", "laser", "sensors"))]
    subprocess.run(["gcc", "-O2", "-shared", "-fPIC", f"-I{CORE}", *map(str, src), "-lm", "-o", so], check=True)
    lib = ctypes.CDLL(str(so))
    lib.shim_start.argtypes = [ctypes.c_float]
    lib.shim_edge.restype = ctypes.c_float
    return lib


def mix(name, rng, volume):
    """Particle sizes in um for one volume of air."""
    if name == "no particles":
        return np.zeros(0)
    if name.startswith("spheres"):
        um, per = float(name.split()[1]), 200
        return np.full(rng.poisson(per * volume), um)
    # (number per cm3, middle size um, spread) of log-normal groups: rough shapes for made-up air
    groups = {"city air": [(1500, 0.15, 1.6), (1.5, 1.8, 2.0)], "smoke": [(8000, 0.18, 1.6)],
              "dust": [(300, 0.15, 1.6), (20, 2.0, 2.0)], "clean room": [(2, 0.2, 1.7)]}[name]
    d = np.concatenate([np.exp(rng.normal(math.log(m), math.log(s), rng.poisson(n * volume))) for n, m, s in groups])
    return d[(d > 0.1) & (d < 12)]


def run(job):
    name, index, table, chain, stray, flicker, seconds, seed, light, kind = job
    lib = library_cached()
    lib.shim_table(kind)
    rng = np.random.default_rng(seed)
    gain, noise = chain
    f = np.fft.rfftfreq(N, 1e-6)
    lib.shim_start(-1.0)
    base = base_for(stray)
    truth, seen = np.zeros(BINS + 2), []
    edges = np.array([lib.shim_edge(i) for i in range(BINS + 1)])
    places = table.shape[1]
    na, um, st = (np.zeros(400000, t) for t in (np.float32, np.float32, np.uint64))
    chunks = max(1, round(seconds / (N * 1e-6)))
    for k in range(chunks + 1):                       # the first chunk only teaches the noise level
        d = mix(name, rng, FLOW * N * 1e-6)
        t = rng.uniform(100, N - 100, len(d))
        spot = rng.integers(0, places, len(d))
        g = np.log(d / GRID[0]) / np.log(GRID[1] / GRID[0])
        i = np.clip(g.astype(int), 0, len(GRID) - 2)
        h = np.exp((1 - g + i) * np.log(table[i, spot]) + (g - i) * np.log(table[i + 1, spot])) * light
        sigma = WAIST * 1e-3 * 2 / 4 / (SPEED * rng.normal(1, 0.03, len(d))) * 1e6      # us
        x = np.zeros(N)
        s = np.arange(-60, 61)
        idx = t.astype(int)[:, None] + s
        ok = (idx >= 0) & (idx < N)
        v = h[:, None] * np.exp(-0.5 * ((idx - t[:, None]) / sigma[:, None])**2)
        np.add.at(x, idx[ok], v[ok])
        if flicker:
            x += stray * light * flicker * rng.normal(size=N) * math.sqrt(0.5e6 / 0.2e6)
        shot = math.sqrt(2 * 1.602e-19 * (stray + 2) * 1e-9 * 0.5e6) * 1e9 * rng.normal(size=N)
        X = np.fft.rfft(x + shot) * 1e-9
        out = []
        for g_, n_ in zip(gain, noise):
            w = np.fft.rfft(rng.normal(size=N)) * n_ * math.sqrt(0.5e6)
            w[0] = 0
            out.append(np.fft.irfft(X * g_ + w, N))
        rest = 3.3 * 43.2 / 143.2 + stray * light * 0.499e-3
        lo = rest + out[0]
        hi = 16 * rest - 15 * base + out[1]
        lo, hi = (np.clip(np.rint(np.clip(q, 0.01, 3.29) * 4095 / 3.3 + rng.normal(0, ENOB_NOISE, N)), 0, 4095).astype(np.uint16) for q in (lo, hi))
        m = lib.shim_run(hi.ctypes.data_as(ctypes.c_void_p), lo.ctypes.data_as(ctypes.c_void_p), N,
                         na.ctypes.data_as(ctypes.c_void_p), um.ctypes.data_as(ctypes.c_void_p), st.ctypes.data_as(ctypes.c_void_p), 400000)
        if k == 0:
            lib.shim_clear()
            continue
        b = np.searchsorted(edges, d, side="right") - 1
        truth += np.array([np.sum(b == j) for j in range(BINS)] + [np.sum(b < 0), np.sum(b >= BINS)])
        seen.append(um[:m].copy())
    r = np.zeros(BINS + 7)
    lib.shim_result(r.ctypes.data_as(ctypes.c_void_p))
    return name, index, truth, r, np.concatenate(seen), chunks * N * 1e-6


_lib = None


def library_cached():
    global _lib
    _lib = _lib or library()
    return _lib


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("detector")
    ap.add_argument("main")
    ap.add_argument("--seconds", type=float, default=20)
    o = ap.parse_args()
    library()
    opt = Optics(STEP)
    tables = {n: np.maximum(signal(opt, GRID, complex(1.53 if n == "dust" else n, -k), n=16000)[0], 1e-6)
              for n, k in ((1.59, 0), (1.45, 0), (1.50, 0), (1.53, 0), ("dust", 0.003))}
    tables["soot"] = np.maximum(signal(opt, GRID, 1.95 - 0.79j, n=16000)[0], 1e-6)
    f = np.fft.rfftfreq(N, 1e-6)
    det, main = read(o.detector), read(o.main)
    chain = response(det, main, f)
    # noise above 500 kHz folds back into the band when sampled
    T = o.seconds
    jobs = [(f"spheres {d}", "spheres", tables[1.59], chain, 4, 0, T / 2, i, 1.0, 0) for i, d in enumerate((0.15, 0.17, 0.18, 0.2, 0.21, 0.25, 0.3, 0.35, 0.5, 0.8, 1.2, 2.0, 3.0, 5.0, 8.0))]
    # spheres use the table for spheres (0), air the table for outdoor particles (1), as the user would set it
    for air, times, seed in (("city air", 3, 20), ("smoke", 1, 21), ("dust", 3, 22), ("clean room", 30, 23)):
        for k in (("dust",) if air == "dust" else (1.50,) if air == "clean room" else (1.45, 1.50, 1.53, "soot")):
            jobs.append((air, str(k), tables[k], chain, 4, 0, T * times, seed, 1.0, 1))
    jobs.append(("city air", "1.50, 0.5 uW stray, 0.2% flicker", tables[1.50], chain, 200, 0.002, T, 25, 1.0, 1))
    jobs += [("no particles", "", tables[1.50], chain, 4, 0, T * 3.75, 30 + i, 1.0, 1) for i in range(4)]
    with Pool(4) as p:
        rows = p.map(run, jobs, chunksize=1)
    lib = library_cached()
    edges = [lib.shim_edge(i) for i in range(BINS + 1)]
    print("Calibration spheres, 200 per cm3: share counted, middle size reported, share in the right size class")
    for name, index, truth, r, um, t in rows:
        if name.startswith("spheres"):
            d = float(name.split()[1])
            j = int(np.searchsorted(edges, d * 1.0001, side="right") - 1)
            n = truth.sum()
            right = f"{100 * r[j] / max(r[:BINS + 2].sum(), 1):.0f}%" if j >= 0 else "-"
            print(f"  {d:5.2f} um   {100 * r[:BINS + 2].sum() / r[BINS + 4] / n:4.0f}%   {np.median(um) if len(um) else 0:.3f} um   {right}")
    print(f"noise {rows[1][3][BINS + 5]:.3f} nA in the counting filter\n")
    empty = [x for x in rows if x[0] == "no particles"]
    print(f"Air without particles: {sum(x[3][:BINS + 2].sum() for x in empty):.0f} counted in {sum(x[5] for x in empty):.0f} s\n")
    print("Mixed air: particles per cm3 in each size class, true and reported")
    print(f"{'':44}" + "".join(f"{a:.2g}-{b:.2g}".rjust(12) for a, b in zip(edges, edges[1:])) + f"   all > {edges[0]:.2g}")
    for name, index, truth, r, um, t in rows:
        if name.startswith("spheres") or name == "no particles":
            continue
        a, b = truth[:BINS] / t / FLOW, r[:BINS] / t / FLOW / r[BINS + 4]
        print(f"{name + ', ' + index:44}" + "".join(f"{x:.3g}/{y:.3g}".rjust(12) for x, y in zip(a, b)) + f"   {a.sum():.4g}/{b.sum():.4g} ({100 * (b.sum() / a.sum() - 1):+.0f}%), live {r[BINS + 4]:.3f}")
