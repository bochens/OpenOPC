#!/usr/bin/env python3
"""Whole-instrument estimate for OpenOPC Light, using the parts and shapes chosen so far.

Follows one particle at many places across the air jet: how bright the laser is there, how
much of its light reaches the photodiode past the nozzles, how that compares with the noise,
and which size the instrument would report. Then it adds up the errors in concentration.

Calculated, not measured. Inputs marked (assumed) have no datasheet value behind them.
Axes as in feasibility.py: laser +x, jet and polarisation y, mirror at -z, photodiode at +z.
Mie phase matrices come from miepython and the mirror-only total is checked against the
sizedistmerge code. Needs numpy, miepython and sizedistmerge.
"""
import csv
import functools
import math
import pathlib

import miepython as mie
import numpy as np
from sizedistmerge.optical_diameter import make_monotone_sigma_interpolator

from feasibility import MIRROR_R, MIRROR_REFLECT, WAVELENGTH_NM, mirror_cone, sigma_um2

LAM = WAVELENGTH_NM / 1000                 # um
PSL = 1.59 + 0j                            # calibration spheres
AIR = 1.50 + 0j                            # ordinary outdoor particles, see section 9
RESP = 0.40                                # A/W, BPW34 near 658 nm (assumed: 0.67 at 950 nm x 0.6)
VERTEX, DIODE, HALF = 14.3, 17.0, 1.325    # mm
# Nozzle steps from light/cad: side, start from beam, outer radius, mm
NOZZLES = [(1, 2.5, 1.35), (1, 11.0, 3.0), (1, 13.5, 4.95), (-1, 2.5, 1.7), (-1, 11.5, 3.0), (-1, 13.5, 4.95)]


# ---- laser ----------------------------------------------------------------------------------
def beam(power_w, fast=17.0, slow=9.5, collimator=4.02, lens=50.0):
    """Peak irradiance (W/um2) and 1/e2 half-widths (mm along mirror axis, um along flow)."""
    half = lambda fwhm: math.tan(math.radians(0.8493 * fwhm))
    wide = collimator * half(fast)
    waist = LAM * lens / (math.pi * collimator * half(slow))
    return 2 * power_w / (math.pi * wide * 1000 * waist), wide, waist


def diode_mw(ma, threshold=65.0):
    return 0.95 * (ma - threshold)         # datasheet: 0.95 mW/mA, 65 mA threshold


OPTICS_T = 0.97 * 0.92 * 0.98              # collimator, uncoated cylinder lens, slits (assumed)


# ---- light collection -------------------------------------------------------------------------
def sphere(n):
    k = np.arange(n) + 0.5
    c, a = 1 - 2 * k / n, np.pi * (1 + 5**0.5) * k
    s = np.sqrt(1 - c * c)
    return np.column_stack([c, s * np.cos(a), s * np.sin(a)])


DIRS = sphere(16_000)


def reaches_diode(src, nozzles=NOZZLES, side=0.0, vertex=VERTEX, detector=DIODE):
    """Mask of directions from src that meet the mirror, miss the nozzles and hit the diode."""
    shift = np.array([side, 0, 0])
    centre = np.array([side, 0, MIRROR_R - vertex])
    oc = np.asarray(src, float) - centre
    b = DIRS @ oc
    p = src + (-b + np.sqrt(b * b - oc @ oc + MIRROR_R**2))[:, None] * DIRS
    on = np.flatnonzero((p[:, 2] < centre[2]) & (np.hypot(*(p - shift)[:, :2].T) < 11.25))
    p, d = p[on], DIRS[on]
    n = (centre - p) / MIRROR_R
    r = d - 2 * np.sum(d * n, 1)[:, None] * n
    q = p + ((detector - p[:, 2]) / r[:, 2])[:, None] * r
    ok = (abs(q[:, 0]) < HALF) & (abs(q[:, 1]) < HALF)
    for a, e in ((np.broadcast_to(src, p.shape), p), (p, q)):
        if nozzles:
            for k in np.linspace(0, 1, 120):
                w = a + k * (e - a)
                rad = np.hypot(w[:, 0], w[:, 2])
                for way, start, radius in nozzles:
                    ok &= ~((way * w[:, 1] >= start) & (rad <= radius))
    mask = np.zeros(len(DIRS), bool)
    mask[on[ok]] = True
    return mask


MU = np.linspace(-1, 1, 3001)
COS2 = (DIRS[:, 1]**2 - DIRS[:, 2]**2) / np.maximum(1 - DIRS[:, 0]**2, 1e-12)


@functools.lru_cache(maxsize=None)
def brightness(d_um, index):
    """Light scattered in each direction, um2/sr."""
    pm = mie.phase_matrix(index, math.pi * d_um / LAM, MU, norm="qsca")
    return math.pi * (d_um / 2)**2 * (np.interp(DIRS[:, 0], MU, pm[0, 0])
                                      + np.interp(DIRS[:, 0], MU, pm[0, 1]) * COS2).astype(np.float32)


def collected(d_um, index, masks):
    """Collected cross-section, um2, for each source position's mask."""
    return 4 * math.pi * masks @ brightness(round(float(d_um), 6), index) / len(DIRS)


def jet_points(radius, offset=0.0):
    """Equal-area points across the jet; offset moves the jet along the mirror axis, mm."""
    pts = []
    for k in range(5):
        r = radius * math.sqrt((k + 0.5) / 5)
        pts += [(r * math.cos(a), 0.0, r * math.sin(a) + offset) for a in np.arange(6) * math.pi / 3 + k * 0.5]
    return np.array(pts)


class Instrument:
    def __init__(self, jet=0.39, offset=0.0, power_mw=None, side=0.0, **optics):
        p = diode_mw(130) if power_mw is None else power_mw
        self.peak, self.wide, self.waist = beam(p * 1e-3 * OPTICS_T, **optics)
        self.pts = jet_points(jet, offset)
        rayleigh = math.pi * self.waist**2 / LAM / 1000          # mm
        spread = np.sqrt(1 + (self.pts[:, 0] / rayleigh)**2)
        self.light = np.exp(-2 * (self.pts[:, 2] / self.wide)**2) / spread
        self.masks = np.array([reaches_diode(p, side=side) for p in self.pts], float)

    def signal(self, d_um, index=PSL):
        """Pulse height in nA at every point in the jet."""
        return collected(d_um, index, self.masks) * self.peak * self.light * MIRROR_REFLECT * RESP * 1e9


BINS = (0.3, 0.4, 0.55, 0.75, 1.0, 1.5, 2.5, 3.5, 5.0, 7.0, 10.0)      # um, recommended


# ---- noise ------------------------------------------------------------------------------------
def noise_na(width_us, cap_pf, stray_uw, rin_db=-130.0, ripple=0.0, matched=False,
             rf=499e3, cf=2e-12):
    """RMS noise in nA. OPA365, by default with the r3 detector board's 499 kohm and 2 pF. rin_db is laser intensity noise, dB/Hz (assumed).
    ripple is a relative rms wobble of the laser inside the pulse band."""
    f = np.logspace(3.3, 7, 4000)
    en = np.exp(np.interp(np.log(f), np.log([1e3, 1e4, 1e5, 1e8]), np.log([12e-9, 5.5e-9, 4.5e-9, 4.5e-9])))
    c = (cap_pf + 11) * 1e-12
    dc = stray_uw * 1e-6 * RESP
    density = (4 * 1.381e-23 * 298 / rf + 2 * 1.602e-19 * (dc + 2e-9)
               + en**2 * (1 / rf**2 + (2 * math.pi * f * c)**2) + dc**2 * 10**(rin_db / 10))
    if matched:      # best possible filter for a Gaussian pulse of this 1/e2 full width
        s = width_us * 1e-6 / 4
        shape = 2 * math.pi * s**2 * np.exp(-(2 * math.pi * f * s)**2)
        var = 1 / np.trapezoid(2 * 2 * shape / density, f)
        converter = 0.02
    else:            # peak of the raw signal after the amplifier and 640 kHz filter
        loop = 50e6 * cf / c      # the amplifier's own limit: 50 MHz divided by its noise gain
        var = np.trapezoid(density / (1 + (f * 2 * math.pi * rf * cf)**2) / (1 + (f / loop)**2) / (1 + (f / 640e3)**2), f)
        converter = 0.07
    return math.sqrt(var * 1e18 + converter**2 + (ripple * dc * 1e9)**2)


def seen(inst, sizes, index, noise):
    """Share of particles whose pulse passes a threshold set at five times the noise."""
    phi = np.vectorize(lambda x: 0.5 * math.erfc(-x / math.sqrt(2)))
    return np.array([phi((inst.signal(d, index) - 5 * noise) / noise).mean() for d in sizes])


# Made-up air: (number per cm3, middle size um, spread) of groups of particles
MIXES = {"city air": [(1500, 0.15, 1.6), (1.5, 1.8, 2.0)], "smoke": [(8000, 0.18, 1.6)]}


def smooth_curve(inst, grid, index):
    """Size in um to pulse height in nA, always rising, for a size table."""
    mean = np.array([inst.signal(d, index).mean() for d in grid])
    to_signal, _ = make_monotone_sigma_interpolator(grid * 1000, mean, response_bins=40)
    return lambda um: to_signal(np.atleast_1d(um) * 1000.0)


def count_errors(inst, fine, mix, index, tables, rng):
    """Error in the count from 0.3 to 10 um, in percent, for particles of this index with each table."""
    d = np.concatenate([np.exp(rng.normal(math.log(m), math.log(s), int(n * 200))) for n, m, s in mix])
    d = d[(d > fine[0]) & (d < fine[-1])]
    rows = np.array([inst.signal(x, index) for x in fine])
    at = np.interp(np.log(d), np.log(fine), np.arange(len(fine)))
    i, spot = np.minimum(at.astype(int), len(fine) - 2), rng.integers(0, rows.shape[1], len(d))
    height = np.exp((1 - at + i) * np.log(rows[i, spot]) + (at - i) * np.log(rows[i + 1, spot]))
    true = np.sum((d >= BINS[0]) & (d < BINS[-1]))
    ends = [t([BINS[0], BINS[-1]]) for t in tables]
    return [100 * (np.sum((height >= a) & (height < b)) / true - 1) for a, b in ends]


def size_at(share, sizes, level):
    return float(np.interp(level, np.maximum.accumulate(share), sizes))


if __name__ == "__main__":
    base = Instrument()
    speed = 2.1                                                  # m/s, clean air 1.75 cm3/s
    width = 2 * base.waist / speed
    print("1. Laser: %.0f mW from the diode at 130 mA, %.0f mW at the jet" % (diode_mw(130), diode_mw(130) * OPTICS_T))
    print("   sheet 1/e2 half-widths %.2f mm x %.1f um, peak %.2e W/um2, pulse %.0f us (1/e2)" % (base.wide, base.waist, base.peak, width))
    print("   brightness at the jet's edge %.0f%%, average %.0f%% of the centre" % (100 * base.light.min(), 100 * base.light.mean()))
    for label, kw in (("least spread", dict(fast=14, slow=7)), ("most spread", dict(fast=20, slow=12))):
        pk, a, b = beam(diode_mw(130) * 1e-3 * OPTICS_T, **kw)
        print("   diode with %s: %.2f mm x %.1f um, peak x%.2f" % (label, a, b, pk / base.peak))

    print("\n2. Light collection check, and share left by the nozzles")
    open_mask = np.array([reaches_diode(np.zeros(3), nozzles=[])], float)
    for d in (0.3, 0.5, 1.0, 3.0):
        full = collected(d, PSL, open_mask)[0]
        print("   %.1f um: ray trace / sizedistmerge %.3f, share after nozzles, jet average %.0f%%"
              % (d, full / sigma_um2(d, mirror_cone(VERTEX))[0], 100 * collected(d, PSL, base.masks).mean() / full))

    print("\n3. Pulse height, nA (jet centre / average / edge)")
    for d in (0.3, 0.5, 1.0, 3.0, 10.0):
        s = base.signal(d)
        print("   %4.1f um %9.2f %9.2f %9.2f" % (d, s[:6].mean(), s.mean(), s.min()))

    print("\n4. Noise, nA rms, and size where 50% / 95% are counted (5-sigma threshold)")
    sizes = np.linspace(0.14, 0.6, 47)
    old = dict(cap_pf=70, rf=1e6, cf=1e-12)                       # r2 board: 1 Mohm, 1 pF, 0.2 V bias
    now = dict(cap_pf=37)                                        # r3 board: 1.0 V bias
    cases = (("now (r3), 0.5 uW stray", dict(now, stray_uw=0.5)),
             ("now, 0.05 uW stray", dict(now, stray_uw=0.05)),
             ("now, 5 uW stray", dict(now, stray_uw=5)),
             ("now, 0.5 uW stray, 0.07% flicker (filtered)", dict(now, stray_uw=0.5, ripple=0.7e-3)),
             ("now, 0.5 uW stray, 0.8% flicker (no filter)", dict(now, stray_uw=0.5, ripple=8e-3)),
             ("now, 0.5 uW stray, laser noise -120 dB/Hz", dict(now, stray_uw=0.5, rin_db=-120)),
             ("now, matched filter", dict(now, stray_uw=0.5, matched=True)),
             ("now, matched filter, 0.07% flicker", dict(now, stray_uw=0.5, matched=True, ripple=0.7e-3)),
             ("old r2 board, 0.5 uW stray", dict(old, stray_uw=0.5)))
    for label, kw in cases:
        n = noise_na(width, **kw)
        out = []
        for index in (PSL, 1.45 + 0j):
            e = seen(base, sizes, index, n)
            out += [size_at(e, sizes, 0.5), size_at(e, sizes, 0.95)]
        print("   %-46s %.3f nA   PSL %.2f / %.2f um   n=1.45 %.2f / %.2f um" % (label, n, *out))

    print("\n5. Reported size, calibrated with PSL: middle error and spread (16 to 84%), percent")
    grid = np.geomspace(0.15, 12, 220)
    layouts = {"now": base, "clean air 3 cm3/s": Instrument(jet=0.32), "jet 0.3 mm off the sheet's middle": Instrument(offset=0.3),
               "6 mm collimator": Instrument(collimator=6.0)}
    noise = noise_na(width, 37, 0.5)
    rng = np.random.default_rng(3)
    for label, inst in layouts.items():
        mean = np.array([inst.signal(d).mean() for d in grid])
        _, to_size = make_monotone_sigma_interpolator(grid * 1000, mean, response_bins=40)
        lo, hi = mean.min() * 1.02, mean.max() * 0.98
        print("   %s: edge brightness %.0f%%, 0.3 um average %.2f nA" % (label, 100 * inst.light.min(), inst.signal(0.3).mean()))
        for index in (PSL, 1.45 + 0j):
            row = []
            for d in (0.3, 0.5, 1.0, 1.5, 2.0, 3.0, 5.0):
                # a narrow spread of true sizes, so one Mie wiggle does not decide the answer
                s = np.concatenate([inst.signal(d * k, index) for k in (0.97, 0.985, 1, 1.015, 1.03)])
                s = np.clip(np.repeat(s, 8) + noise * rng.normal(size=len(s) * 8), lo, hi)
                est = to_size(s) / 1000 / d
                a, m, b = np.percentile(est, [16, 50, 84])
                row.append("%g um %+.0f (%.0f)" % (d, 100 * (m - 1), 50 * (b - a)))
            print("      n=%.2f  " % index.real + "  ".join(row))

    print("\n   Share of PSL counted in the right bin, sizes spread evenly over each bin (now)")
    mean = np.array([base.signal(d).mean() for d in grid])
    _, to_size = make_monotone_sigma_interpolator(grid * 1000, mean, response_bins=40)
    for edges in (BINS, (0.3, 0.4, 0.5, 0.65, 0.8, 1, 1.3, 1.6, 2, 2.5, 3, 4, 5, 6.5, 8, 10)):
        out = []
        for lo, hi in zip(edges, edges[1:]):
            s = np.concatenate([base.signal(d) for d in np.geomspace(lo, hi, 22)[1:-1]])
            est = to_size(np.clip(s, mean.min() * 1.02, mean.max() * 0.98)) / 1000
            out.append("%g-%g: %.0f%%" % (lo, hi, 100 * np.mean((est >= lo) & (est < hi))))
        print("   " + "  ".join(out))

    print("\n6. Counts above 0.3 um when the signal drifts")
    steep = np.log(base.signal(0.32).mean() / base.signal(0.28).mean()) / np.log(0.32 / 0.28)
    for cmd, gsd in ((0.10, 1.8), (0.15, 1.7)):
        above = lambda d: 0.5 * math.erfc(math.log(d / cmd) / math.log(gsd) / math.sqrt(2))
        slope = math.log(above(0.31) / above(0.29)) / math.log(0.31 / 0.29)
        print("   signal grows as size^%.1f; particles around %.2f um: 10%% less light means %.0f%% fewer counts"
              % (steep, cmd, -100 * ((0.9)**(-slope / steep) - 1)))
    for t0 in (60, 100):
        rise = 65 * (math.exp(10 / t0) - 1)
        print("   laser 10 C warmer at fixed current, T0 = %d K (assumed): %.0f%% less light" % (t0, 100 * rise / 65))

    print("\n7. Overlap at 1 cm3/s: share of counts lost, dead time 1.5 pulse widths (%.0f us)" % (1.5 * width))
    for n in (100, 600, 1000, 2000):
        print("   %5d /cm3: %.1f%%" % (n, 100 * (1 - math.exp(-n * 1.5 * width * 1e-6))))

    print("\n8. Concentration error for particles well above the limit, percent (guesses marked)")
    parts = {"flow calibration against a reference meter (assumed)": 3.0, "flow sensor span and repeatability, after calibration": 1.0,
             "flow sensor zero, 0.08 Pa of 67 Pa": 0.1, "air viscosity, 10 C, not corrected": 2.4,
             "leaks and air volume change (assumed)": 2.0, "overlap at 600 /cm3, corrected to a third": 0.5}
    for k, v in parts.items():
        print("   %-55s %.1f" % (k, v))
    print("   together, added as squares: %.1f%%" % math.sqrt(sum(v * v for v in parts.values())))
    print("   flow tube bore 0.1 mm off 1.6 mm, never calibrated: %.0f%%" % (100 * ((1.7 / 1.6)**4 - 1)))
    print("   counts above 0.3 um also move about 10% for each 10% change in laser light")

    print("\n9. Error in the count from 0.3 to 10 um when the air differs from the size table, percent")
    print("   Published indices of dry outdoor particles: mostly 1.49 to 1.55 (Moore et al. 2021,")
    print("   doi 10.5194/amt-14-4517-2021). Water has 1.33, so moist particles are lower (1.45: assumed).")
    print("   %-28s %12s %16s" % ("", "spheres 1.59", "outdoor air 1.50"))
    fine = np.geomspace(0.1, 12, 200)
    psl, air = (smooth_curve(base, grid, n) for n in (PSL, AIR))
    for name, mix in MIXES.items():
        for index in (1.40, 1.45, 1.50, 1.53, 1.55, 1.59, 1.75 + 0.5j):
            e = count_errors(base, fine, mix, complex(index).conjugate(), (psl, air), rng)
            print("   %-28s %+12.0f %+16.0f" % ("%s, %s" % (name, "soot, 1.75 + 0.5i" if index.imag else "%.2f" % index), *e))

    with open(pathlib.Path(__file__).with_name("pulse_height_table.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["diameter_um", "current_nA", "centre_nA", "edge_nA", "smoothed_nA", "current_index_1.45_nA",
                    "current_index_1.50_nA", "smoothed_index_1.50_nA"])
        table = np.concatenate([np.geomspace(0.1, 0.2, 25)[:-1], np.geomspace(0.2, 12, 140)])
        for d in table:
            x, y = base.signal(d), base.signal(d, AIR).mean()
            smooth, smooth_air = psl(d)[0], air(d)[0]
            smooth = smooth if math.isfinite(smooth) else x.mean()      # outside the fitted range
            smooth_air = smooth_air if math.isfinite(smooth_air) else y
            w.writerow(["%.4f" % d] + ["%.4g" % v for v in (x.mean(), x[:6].mean(), x.min(), smooth,
                                                            base.signal(d, 1.45 + 0j).mean(), y, smooth_air)])
    print("\nWrote pulse_height_table.csv: average over the jet, %.0f mW at the jet" % (diode_mw(130) * OPTICS_T))
