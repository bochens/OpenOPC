#!/usr/bin/env python3
"""Particles of known size through the calculated optics, the sensor board and the firmware's own counting code.

The tests in C use simple pulses. This one takes the light of each particle, its speed and its place in the air stream from
the sizing test of all instruments (checks/sizing). It sends the scatter signals and the noise through the response of the sensor
board (from its schematic) and gives the three signals to the firmware, compiled for this computer.
Simulated, not measured.

Needs numpy, scipy and gcc.  Run: python chain_test.py [pulses] [clean] [mix]   (about 25 minutes for all)
"""
import ctypes
import math
import pathlib
import re
import subprocess
import sys
import tempfile

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
CORE, ROOT = HERE.parent / "core", HERE.parents[2]
LIGHT, SIZING = ROOT / "firmware/core", ROOT / "checks/sizing"
sys.path[:0] = [str(SIZING), str(SIZING / "instruments")]
import common as C  # noqa: E402
import micro  # noqa: E402
import sizing  # noqa: E402

INS = micro.ins
OVER, RATE = 4, 1_000_000                              # calculated points per sample, samples per second
FLOW = INS.flow                                        # cm3/s
SPHERES, AIR, HUMID = 0, 1, 2                          # particles_t in firmware/core/sizing.h
EDGES = [float(x) for x in re.findall(r"[\d.]+(?=f)", re.search(r"bin_edges_um.*?};", (CORE / "response_table.c").read_text(), re.S)[0])]
SPREAD = float(re.search(r"SPREAD ([\d.]+)", (CORE / "air.c").read_text())[1])
OPTICS = sizing.Optics(INS)
TABLES = {k: OPTICS.table(f, C.GRID)[0][:, 0] for k, f in C.PARTICLES.items()}          # A, [size][place]
CHANNEL = sizing.Channel(OPTICS, 0, C.CASES["expected"])
CONVERTER = 0.7e-3                                     # V rms, each signal by itself
failed = 0


def library():
    out = pathlib.Path(tempfile.mkdtemp()) / "chain.so"
    subprocess.run(["gcc", "-O2", "-shared", "-fPIC", "-include", CORE / "design.h", "-I", LIGHT, "-I", CORE, HERE / "chain_shim.c", LIGHT / "detector.c",
                    LIGHT / "sizing.c", CORE / "merge.c", CORE / "response_table.c", "-lm", "-o", out], check=True)
    return ctypes.CDLL(str(out))


LIB = library()
# Response of the three signals of the sensor board: V per A, poles in Hz, and (frequency, Q) of a pair of poles. Taken from
# a simulation of every part in its schematic, with the cable and the converter's input filter. Within 1% up to 500 kHz.
BOARD = {"high": (16.0e6, (93.4e3, 2.04e6, 16e6), (411.7e3, 0.534)), "low": (-1.0e6, (92.9e3, 525e3, 2.44e6), None),
         "large": (-0.0399e6, (150e3, 367e3), (818e3, 0.2255))}


def response(name, f):
    gain, poles, pair = BOARD[name]
    h = gain + 0j * f
    for p in poles:
        h = h / (1 + 1j * f / p)
    return h / (1 + 1j * f / (pair[0] * pair[1]) - (f / pair[0])**2) if pair else h


def signals(peak, sigma, at, seconds, rng):
    """The three signals in counts for scatter signals of these heights in A, half lengths in s and times in s."""
    n = int(seconds * RATE) * OVER
    dt = 1 / RATE / OVER
    x = np.zeros(n)
    for a, s, t in zip(peak, sigma, at):
        i = np.arange(max(0, int((t - 5 * s) / dt)), min(n, int((t + 5 * s) / dt) + 1))
        x[i] += a * np.exp(-0.5 * ((i * dt - t) / s)**2)
    f = np.fft.rfftfreq(n, dt)
    power = sum(CHANNEL.find.parts[k] for k in ("light", "flicker", "amplifier"))              # A2 per Hz
    x += np.sqrt(C.Q * np.maximum(x, 0) / dt) * rng.standard_normal(n)                    # the light's own noise
    spectrum = np.fft.rfft(x) + np.fft.rfft(rng.standard_normal(n)) * np.sqrt(np.interp(f, sizing.F, power) / (2 * dt))
    slow = 1j * f / (1j * f + 15.9)                    # the capacitor before SIG_HI. The limit comes ahead of it
    v = np.fft.irfft(spectrum * response("high", f), n)
    v = np.fft.irfft(np.fft.rfft(np.minimum(v, 2.67)) * slow, n)
    high = 0.30 + v
    low = np.maximum(0.76, 1.65 + np.fft.irfft(spectrum * response("low", f), n))
    large = 3.0 + np.fft.irfft(spectrum * response("large", f) * 1j * f / (1j * f + 6), n)
    out = []
    for v in (high, low, large):
        v = v[::OVER] + CONVERTER * rng.standard_normal(n // OVER)
        out.append(np.clip(np.rint(v / 3.3 * 4095), 0, 4095).astype(np.uint16))
    return out


def firmware(sig, kind):
    room = 400_000
    na, um, width, start = (np.zeros(room, np.float32) for _ in range(4))
    flags, noise, live = np.zeros(room, np.int32), ctypes.c_float(), ctypes.c_float()
    ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    k = LIB.chain_run(*map(ptr, sig), len(sig[0]), kind, ptr(na), ptr(um), ptr(width), ptr(flags), ptr(start), room, ctypes.byref(noise), ctypes.byref(live))
    good = (flags[:k] & 12) == 0
    return dict(na=na[:k][good], um=um[:k][good], width=width[:k][good], start=start[:k][good] / RATE, flags=flags[:k][good],
                thrown=int((~good).sum()), noise=noise.value, live=live.value)


def particles(kind, d, rng, speed=None):
    """Heights and half lengths for particles at random places in the stream"""
    lg = np.log(C.GRID)
    at = rng.integers(0, TABLES[kind].shape[1], len(d))
    logs = np.log(TABLES[kind])
    i = np.clip(np.searchsorted(lg, np.log(d)) - 1, 0, len(lg) - 2)
    w = (np.log(d) - lg[i]) / (lg[i + 1] - lg[i])
    peak = np.exp((1 - w) * logs[i, at] + w * logs[i + 1, at])
    v = sizing.draw_speeds(INS, rng.random(len(d))) if speed is None else np.full(len(d), speed)
    thick = np.hypot(INS.lasers[0]["thick_um"] / 2, d / 4)                                # large ones are thicker than the light
    return peak, thick * 1e-6 / v


def row(kind, table, sizes, seed, speed=None, every=1.2e-3):
    """Equal particles, one after another, every so many seconds. Sizes spread by 3%, as for good calibration spheres."""
    rng = np.random.default_rng(seed)
    d = sizes * np.exp(0.03 * rng.standard_normal(len(sizes)))
    peak, sigma = particles(kind, d, rng, speed)
    t = 0.15 + np.arange(len(d)) * every + rng.random(len(d)) * 2e-4
    got = firmware(signals(peak, sigma, t, t[-1] + 0.01, rng), table)
    near = np.abs(got["start"][:, None] - t).argmin(1) if len(got["start"]) else np.zeros(0, int)
    return peak, sigma, got, near


def say(ok, text):
    global failed
    failed += not ok
    print("   %s  %s" % (text, "ok" if ok else "FAILED"), flush=True)


def pulses():
    print("1. What the sensor board does to a scatter signal of 1.2 um beads")
    n = 600
    for speed in (1.9, 2.7, 3.8):
        peak, sigma, got, near = row("calibration spheres", SPHERES, np.full(n, 1.2), 3, speed)
        kept = np.median(got["na"] / peak[near] / 1e9)
        area = np.median(got["width"])**2
        back = sigma[0] * 1e6 * math.sqrt(2 * math.pi) / math.sqrt(area - SPREAD)
        say(abs(back - 1) < 0.05 and (speed != 2.7 or abs(kept - 1) < 0.03),
            "%.1f m/s: height %.3f of the real one, air speed from the scatter signal length %.3f of the real one" % (speed, kept, back))
    print("\n2. From the most sensitive signal to the others: height read against real height, 10 us scatter signals")
    rng = np.random.default_rng(4)
    for na in (1, 10, 50, 100, 140, 170, 250, 500, 620, 700, 1000, 3000, 10000, 40000):
        t = 0.15 + np.arange(200) * 5e-3
        got = firmware(signals(np.full(200, na * 1e-9), np.full(200, 2.5e-6), t, t[-1] + 0.01, rng), SPHERES)
        r = got["na"] / na
        say(200 <= len(r) < 205 and abs(np.median(r) - 1) < 0.08, "%6d nA: %3d of 200 found, height %.3f, spread %.1f%%" % (na, len(r), np.median(r), 100 * r.std()))
    print("\n3. Share of particles found, outdoor air")
    for d in (0.22, 0.25, 0.28, 0.30, 0.35, 0.5):
        _, _, got, _ = row("outdoor", AIR, np.full(1500, d), 5)
        share = len(got["na"]) / 1500
        say(d < 0.3 or share > (0.8 if d < 0.35 else 0.95), "%.2f um: %5.1f%%" % (d, 100 * share))
    print("\n4. Sizes. Far off means wrong by more than a factor of 1.6. At most 5% may be, 8% in humid air. Particles that are not like the table are shown without a limit")
    for kind, table in (("calibration spheres", SPHERES), ("outdoor", AIR), ("moist", AIR), ("moist", HUMID), ("sulfate-like", AIR), ("mineral dust", AIR)):
        for d in (0.35, 0.5, 0.7, 1.0, 1.5, 2.5, 4.0, 7.0, 12.0, 25.0, 35.0):
            n = 500 if d < 20 else 150
            _, _, got, _ = row(kind, table, np.full(n, d), 6, every=1.2e-3 if d < 20 else 12e-3)
            um = got["um"]
            off = np.abs(np.log(um / d)) > math.log(1.6)
            lo, mid, hi = np.percentile(um, (16, 50, 84))
            say(0.95 < len(um) / n < 1.03 and (off.mean() < (0.08 if table == HUMID else 0.05) or table == AIR and kind != "outdoor"),
                "%-32s %5.2f um: %3d of %d found, size %5.2f (%5.2f to %5.2f), %2.0f%% far off" % (kind + (", humid air's table" if table == HUMID else ""), d, len(um), n, mid, lo, hi, 100 * off.mean()))


def clean():
    rng = np.random.default_rng(7)
    n = below = 0
    for _ in range(75):
        got = firmware(signals([], [], [], 4.05, rng), AIR)
        n += int((got["um"] >= EDGES[0]).sum())
        below += int((got["um"] < EDGES[0]).sum())
    print("\n5. Air without particles")
    say(n <= 1, "%d false counts in 5 minutes, and %d below %.2f um, which are not reported. Noise found %.3f nA" % (n, below, EDGES[0], got["noise"]))


def mix():
    print("\n6. Known mixtures, sampled air as the firmware calculates it. Counts from 0.3 um up")
    vol = lambda d: (d**3).sum()
    rough = (0.3, 0.4, 0.6, 1.0, 2.5, 5.0, 10.0, 40.0)
    airs = [(name, *air, AIR) for name, air in C.AIR.items()]
    airs += [(name + ", its table", *air, HUMID) for name, air in C.AIR.items() if air[1] == "moist"]
    for name, groups, kind, table in airs:
        rng = np.random.default_rng(8)
        seconds, parts = 4.0, 1 if name == "smoke" else 6
        truth, found, live = [], [], []
        for _ in range(parts):
            d = C.draw(groups, FLOW * seconds, rng, 0.12)
            t = np.sort(rng.random(len(d))) * (seconds - 0.2) + 0.15
            peak, sigma = particles(kind, d, rng)
            got = firmware(signals(peak, sigma, t, seconds, rng), table)
            truth.append(d), found.append(got["um"]), live.append(got["live"])
        truth, found = np.concatenate(truth), np.concatenate(found)
        share = 1 / np.mean(live)
        a, b = np.histogram(truth, rough)[0], np.histogram(found, rough)[0] * share
        fine = lambda d: d[(d > 0.3) & (d < 2.5)]
        total = b.sum() / max(a.sum(), 1)
        pm = share * vol(fine(found)) / vol(fine(truth))
        say(abs(total - 1) < 0.2 + 2 / math.sqrt(max(a.sum(), 1)) or table == AIR and kind in ("moist", "sulfate-like"), "%-24s %6d real, %6.0f counted (%+3.0f%%); volume of 0.3 to 2.5 um %3.0f%% of the real one; live %.3f" % (
            name, a.sum(), b.sum(), 100 * (total - 1), 100 * pm, np.mean(live)))
        print("      from %s um" % "  ".join("%6.2f" % e for e in rough[:-1]))
        print("      real    %s" % "  ".join("%6d" % x for x in a))
        print("      counted %s" % "  ".join("%6.0f" % x for x in b))


if __name__ == "__main__":
    jobs = dict(pulses=pulses, clean=clean, mix=mix)
    for word in sys.argv[1:] or jobs:
        jobs[word]()
    print("RESULT:", "FAIL, %d" % failed if failed else "pass")
    sys.exit(failed != 0)
