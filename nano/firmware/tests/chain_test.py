#!/usr/bin/env python3
"""Particles of known size through the calculated optics, the real amplifier values and the firmware's own code.

The tests in C use simple pulses. This one takes the pulses from nano/analysis/counting_test.py, which passes them
through the circuit of the schematic, and checks the two numbers that the firmware needs from that circuit: how much
of a pulse's height is left, and how much longer the pulse gets. Then it sorts particles into the size classes.
Simulated, not measured. Needs numpy, miepython, sizedistmerge and gcc.  Run: python chain_test.py   (about a minute)
"""
import ctypes
import pathlib
import subprocess
import sys
import tempfile

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
NANO = HERE.parents[1]
LIGHT = NANO.parent / "firmware" / "core"
sys.path.insert(0, str(NANO / "analysis"))
import counting_test as ct  # noqa: E402
import nano_model as nm  # noqa: E402

SPREAD = 3.8             # us squared, in core/fan.c
AMPLIFIER = 0.949        # in tools/make_response_table.py
EDGES = (0, 0.35, 0.45, 0.9, 1.6, 2.5, 4, 6, 10, 20)
SPHERES, AIR = 0, 1      # particles_t in firmware/core/sizing.h


def library():
    out = pathlib.Path(tempfile.mkdtemp()) / "chain.so"
    core = NANO / "firmware" / "core"
    subprocess.run(["gcc", "-O2", "-shared", "-fPIC", "-include", core / "design.h", "-I", LIGHT, HERE / "chain_shim.c",
                    LIGHT / "detector.c", LIGHT / "sizing.c", core / "response_table.c", "-lm", "-o", out], check=True)
    return ctypes.CDLL(str(out))


LIB = library()
last = {}


def find(hi, lo, sigma=6.0):
    """Takes the place of counting_test.find. What it finds is kept in last."""
    room = 200_000
    na, um, width, start = (np.zeros(room, np.float32) for _ in range(4))
    flags, noise = np.zeros(room, np.int32), ctypes.c_float()
    ptr = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    k = LIB.chain_run(ptr(hi), ptr(lo), len(hi), last["kind"], ptr(na), ptr(um), ptr(width), ptr(flags), ptr(start), room,
                      ctypes.byref(noise))
    good = (flags[:k] & 12) == 0                     # neither too short nor too long for a particle
    last.update(um=um[:k][good], width=width[:k][good], noise=noise.value)
    return na[:k][good], start[:k][good], flags[:k][good], int((~good).sum()), 0.0


def main():
    ct.find = find
    failed = 0
    print("1. What the amplifier does to a pulse. The firmware assumes %.3f of the height, and %.1f us2 more spread" % (AMPLIFIER, SPREAD))
    last["kind"] = SPHERES
    for speed in (0.7, 1.1, 1.5):
        c = ct.Counter(speed=speed)
        real = np.mean(c.m.fwhm / 2.3548)            # standard deviation of the light along the air, um
        for d in (1.2, 3.0):
            got = c.run([d] * 600, seed=3, spacing=1400)
            sd2 = (last["width"].mean() / 2.5066)**2
            kept = np.median(got["na"] / c.brightness(d)[got["place"][:len(got["na"])]])
            answer = 4 * real / (4 * np.sqrt(sd2 - SPREAD))
            ok = abs(answer / speed - 1) < 0.03 and (speed != 1.1 or abs(kept / AMPLIFIER - 1) < 0.02)
            failed += not ok
            print("   %.1f m/s, %.1f um: %.3f of the height, %.2f us2, air speed from the flashes %.2f m/s  %s" % (
                speed, d, kept, sd2 - (real / speed)**2, answer, "ok" if ok else "FAILED"))
    print("\n2. Size classes: share of the counted particles in the right class, and off by more than one class")
    for label, index, kind in (("beads", nm.PSL, SPHERES), ("n = 1.50", 1.50 + 0j, AIR), ("n = 1.45", 1.45 + 0j, AIR), ("n = 1.53", 1.53 + 0j, AIR)):
        c = ct.Counter(index=index)
        last["kind"] = kind
        for d in (0.4, 0.7, 1.2, 2.0, 3.0, 5.0, 8.0):
            c.run([d] * 500, seed=5, spacing=1500)
            off = np.abs(np.digitize(last["um"], EDGES) - np.digitize(d, EDGES))
            ok = len(last["um"]) > 485 and (off > 1).mean() < 0.02
            failed += not ok
            print("   %-9s %3.1f um: %3d of 500 counted, size %.2f um, %3.0f%% right, %.0f%% far off  %s" % (
                label, d, len(last["um"]), np.median(last["um"]), 100 * (off == 0).mean(), 100 * (off > 1).mean(), "ok" if ok else "FAILED"))
    print("\nnoise that the firmware finds: %.3f nA" % last["noise"])
    print("RESULT:", "FAIL, %d" % failed if failed else "pass")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
