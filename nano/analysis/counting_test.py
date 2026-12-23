#!/usr/bin/env python3
"""Known particles in, counts out: simulated Nano pulses through the firmware's own counting code.

Each particle crosses the light at a random place in the jet and gets its brightness from nano_model.py. The current
passes through the real amplifier values (R12, C22, R15 to R18), gets the amplifier's own noise, is rounded by two
12-bit converters at 1 million samples a second, and goes to firmware/core/detector.c, compiled here with gcc.
Simulated, not measured. Needs numpy, miepython, sizedistmerge and gcc.
Run: python counting_test.py [efficiency | clean | crowd | mix]    (no word: all four, about 2 minutes)
Stray light: 0.07 uW, what stray_light.py finds. 0.2 uW stands for dust on the walls or a poor print.
"""
import ctypes
import pathlib
import subprocess
import sys
import tempfile

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "electronics" / "analysis"))
import nano_model as nm  # noqa: E402
import signal_chain as sc  # noqa: E402

FS, OVER = 1_000_000, 4                 # converter rate, finer steps used for the analogue part
N = 1 << 20                             # converter samples in one run, 1.05 s
SETTLE = 65536 + 2000                   # samples in which the firmware learns the noise
BASE = 300                              # counts at which the high-gain channel rests, as in the firmware
FLICKER = 5e-4                          # laser flicker, rms share of the stray light, spread over 200 kHz (assumed)


def library():
    out = pathlib.Path(tempfile.mkdtemp()) / "finder.so"
    core = HERE.parents[1] / "firmware" / "core"
    subprocess.run(["gcc", "-O2", "-shared", "-fPIC", "-I", core, HERE / "counting_shim.c", core / "detector.c", "-o", out], check=True)
    return ctypes.CDLL(str(out))


LIB = library()
FREQ = np.fft.rfftfreq(N * OVER, 1 / (FS * OVER))


def chains():
    """Current to voltage at each converter input, and the noise density there (V, V/rtHz)."""
    op, cd = sc.OPAMPS["OPA365"], sc.DIODES["BPW34, 1 V bias"]
    zt, ng, _ = sc.loop(op, cd, sc.RF, sc.CF)
    at = lambda y, first: np.interp(FREQ, sc.f, y, left=first)
    z = at(zt.real, sc.RF) + 1j * at(zt.imag, 0.0)
    low = 1 / (1 + 1j * FREQ / sc.F_LO)
    high = sc.GAIN_HI / ((1 + 1j * FREQ / sc.F_GBW) * (1 + 1j * FREQ / sc.F_HI))
    g = np.maximum(FREQ, 100)
    en = np.exp(np.interp(np.log(g), np.log(op["en"][0]), np.log(op["en"][1])))
    amp = lambda stray: np.sqrt((en * at(abs(ng), 1.0))**2 + (4 * sc.K * sc.T / sc.RF + 2 * sc.Q * stray
                                + (stray * FLICKER)**2 / 200e3 * (FREQ < 200e3)) * abs(z)**2)
    second = np.sqrt(sc.EN_HI**2 + 4 * sc.K * sc.T * 1e3)
    return z, low, high, amp, second


Z, LOW, HIGH, AMP, SECOND = chains()


def converters(current, stray, rng, quiet=False):
    """Both converters' readings for a current in A, sampled at FS * OVER."""
    n = N * OVER
    scale = np.sqrt(n * FS * OVER / 2)
    white = lambda: (rng.standard_normal(len(FREQ)) + 1j * rng.standard_normal(len(FREQ))) / np.sqrt(2) * scale * (not quiet)
    first = np.fft.rfft(current) * Z + white() * AMP(stray)
    low = np.fft.irfft(first * LOW, n)[::OVER]
    high = np.fft.irfft((first * LOW + white() * SECOND) * HIGH, n)[::OVER]
    codes = lambda v: np.clip(np.round(v / sc.LSB + rng.standard_normal(N) * (not quiet)), 0, 4095).astype(np.uint16)
    return codes(high + BASE * sc.LSB), codes(low + sc.VREF + stray * sc.RF)


def find(hi, lo, sigma=6.0):
    room = 200_000
    height, start = np.zeros(room, np.float32), np.zeros(room, np.float32)
    flags, busy = np.zeros(room, np.int32), ctypes.c_double()
    ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    k = LIB.find_pulses(ptr(hi), ptr(lo), len(hi), ctypes.c_float(sigma), ptr(height), ptr(start), ptr(flags), room, ctypes.byref(busy))
    na = height[:k] * sc.LSB / sc.RF * 1e9 / np.where(flags[:k] & 1, 1, sc.GAIN_HI)
    good = (flags[:k] & 12) == 0                     # neither too short nor too long for a particle
    return na[good], start[:k][good], flags[:k][good], int((~good).sum()), busy.value


class Counter:
    def __init__(self, speed=nm.SPEED, index=nm.PSL):
        self.m, self.index, self.cache = nm.Nano(speed=speed), index, {}

    def brightness(self, d):
        return self.cache.setdefault(round(d, 3), None) if self.cache.get(round(d, 3)) is not None else self._new(round(d, 3))

    def _new(self, d):
        self.cache[d] = self.m.signal(d, self.index)
        return self.cache[d]

    def run(self, sizes_um, stray_uw=0.07, seed=1, quiet=False, spacing=None):
        """One run. sizes_um: size of every particle that crosses while the firmware counts."""
        rng = np.random.default_rng(seed)
        k = len(sizes_um)
        t = np.sort(rng.uniform(SETTLE, N - 500, k)) if spacing is None else SETTLE + 500 + spacing * np.arange(k)
        place = rng.integers(0, len(self.m.pts), k)
        current = np.zeros(N * OVER)
        for ti, di, pi in zip(t, sizes_um, place):
            s = self.m.fwhm[pi] / 2.3548 / self.m.speed * OVER       # samples of the fine grid (um / (m/s) = us)
            a, c = int((ti * OVER) - 6 * s), ti * OVER
            x = np.arange(a, a + int(12 * s) + 1)
            keep = x < len(current)
            current[x[keep]] += self.brightness(di)[pi] * 1e-9 * np.exp(-0.5 * ((x[keep] - c) / s)**2)
        hi, lo = converters(current, stray_uw * 1e-6 * 0.42, rng, quiet)
        na, start, flags, rejected, busy = find(hi, lo)
        after = start > SETTLE - 200
        return dict(na=na[after], start=start[after], true=t, place=place, rejected=rejected, busy=busy,
                    volume=(N - 500 - SETTLE) / FS * self.m.flow)

    def scale(self):
        """Height that the firmware reports for a pulse of 1 nA, from noise-free pulses."""
        got = self.run([1.0] * 300, quiet=True, spacing=2500)
        return np.median(got["na"] / self.brightness(1.0)[got["place"][:len(got["na"])]])


def efficiency():
    print("1. Share of single-size particles that the firmware counts (about 1000 particles each)")
    sizes = [0.25, 0.30, 0.33, 0.36, 0.40, 0.45, 0.5, 0.7, 1.0, 2.5, 5.0, 10.0]
    print("   %-38s" % "size in um" + "".join("%6g" % d for d in sizes))
    rows = {}
    for label, speed, index, stray in (("latex beads, 0.07 uW stray light", nm.SPEED, nm.PSL, 0.07), ("n = 1.45, 0.07 uW", nm.SPEED, 1.45 + 0j, 0.07),
                                       ("latex beads, 0.2 uW", nm.SPEED, nm.PSL, 0.2), ("latex beads, 0.07 uW, jet at 1.4 m/s", 1.4, nm.PSL, 0.07)):
        c = Counter(speed, index)
        rows[label] = [len(c.run([d] * 1000, stray, seed=7, spacing=900)["na"]) / 1000 for d in sizes]
        print("   %-38s" % label + "".join("%5.0f%%" % (100 * v) for v in rows[label]))
    return sizes, rows


def clean(seconds=60):
    c, false, rejected = Counter(), 0, 0
    runs = round(seconds / ((N - SETTLE) / FS))
    for seed in range(runs):
        got = c.run([], seed=100 + seed)
        false, rejected = false + len(got["na"]), rejected + got["rejected"]
    print(f"\n2. Filtered air for {seconds} s: {false} false counts, {rejected} blips thrown away as too short or too long")
    return false


def crowd():
    print("\n3. Crowded air, 0.5 um beads: what the firmware reports after its own correction for the time it was busy")
    c, rows = Counter(), []
    for per_cm3 in (10, 100, 1000, 3000, 10000):
        seen = truth = 0
        for seed in range(6 if per_cm3 < 1000 else 2):
            volume = (N - 500 - SETTLE) / FS * c.m.flow
            k = np.random.default_rng(seed).poisson(per_cm3 * volume)
            got = c.run([0.5] * k, seed=200 + seed)
            seen, truth = seen + len(got["na"]) / max(1 - got["busy"], .1), truth + k
        rows.append((per_cm3, seen / max(truth, 1)))
        print("   %6d per cm3: reports %.1f%% of the particles (%d went in)" % (per_cm3, 100 * seen / max(truth, 1), truth))
    return rows


def mix():
    print("\n4. A known mix, 0.25 to 10 um, sorted into size classes. The size table is for n = 1.50, between water-rich and dusty air")
    table = Counter(index=1.50 + 0j)
    k = table.scale()
    grid = np.geomspace(0.2, 12, 160)
    curve = nm.smooth_curve(table.m, grid, 1.50 + 0j) * k
    fine = np.geomspace(0.2, 12, 200)
    vol = lambda x: (x[(x > 0.3) & (x < 2.5)]**3).sum()
    for label, index in (("n = 1.45", 1.45 + 0j), ("n = 1.50", 1.50 + 0j), ("dust, n = 1.55 + 0.002i", 1.55 + 0.002j)):
        c, rng, truth, got_all = Counter(index=index), np.random.default_rng(3), [], []
        for seed in range(6):
            d = np.concatenate([rng.lognormal(np.log(0.45), 0.35, 420), rng.lognormal(np.log(2.2), 0.5, 180)])
            d = np.round(fine[np.clip(np.searchsorted(fine, d), 0, 199)], 3)
            d = rng.permutation(d[(d > 0.25) & (d < 10)])
            got = c.run(d, seed=300 + seed)
            truth.append(d), got_all.append(np.exp(np.interp(np.log(got["na"]), np.log(curve), np.log(grid))))
        truth, got_all = np.concatenate(truth), np.concatenate(got_all)
        a, b = np.histogram(truth, nm.BINS)[0], np.histogram(got_all, nm.BINS)[0]
        print("   %-24s" % label + "  ".join("%g-%g: %d->%d" % (lo, hi, x, y) for lo, hi, x, y in zip(nm.BINS, nm.BINS[1:], a, b)))
        print("   %-24sall above 0.4 um %d->%d, volume from 0.3 to 2.5 um (PM2.5 follows it) %.0f%% of the real one" % (
            "", (truth > .4).sum(), (got_all > .4).sum(), 100 * vol(got_all) / vol(truth)))


if __name__ == "__main__":
    jobs = dict(efficiency=efficiency, clean=clean, crowd=crowd, mix=mix)
    for word in sys.argv[1:] or jobs:
        jobs[word]()
