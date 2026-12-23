#!/usr/bin/env python3
"""Estimate for OpenOPC Micro, the pump-free wide-range counter: light, sizing, counting area, air and inlet.

Calculated, not measured. Only numpy is needed. Values marked (assumed) have no datasheet behind them.
Axes: laser +x, air flow and laser polarisation along y, z across the flat beam. The air leaves a slot
5 mm long (x) and 0.8 mm wide (z). A lens pair looks at the crossing from TILT degrees off the laser's
forward direction, in the x-z plane, and forms an image on a row of small photodiodes.
Laser power, beam and amplifier noise follow the repo's light/analysis/instrument_model.py.
"""
import csv
import math
import pathlib

import numpy as np

HERE = pathlib.Path(__file__).parent
LAM = 0.658                       # um
PSL, SULFATE, DUST = 1.59, 1.45, 1.52 + 0.003j
SLOT_X, SLOT_Z = 5.0, 0.8         # mm
SPEED = 4.0                       # m/s
TILT, HALF = 55.0, 36.0           # degrees, lens axis and half-angle (lens NA 0.62, rim not used)
LENS_T = 0.92**2                  # two uncoated lenses, two surfaces each
RESP = 0.40                       # A/W near 658 nm (datasheet 0.39 at 633 nm)
BLUR = 0.15                       # mm rms at the particle, from imperfect moulded lenses (assumed)
PITCH, WIDE, TALL = 1.0, 0.9, 1.45     # mm, photodiode elements
rng = np.random.default_rng(1)


# ---- laser: same diode, collimator and 50 mm cylinder lens as OpenOPC Light, 54 mW at the jet ----
def beam(power_w=0.95e-3 * 65 * 0.97 * 0.92 * 0.98, collimator=4.02, lens=50.0):
    half = lambda fwhm: math.tan(math.radians(0.8493 * fwhm))
    wide = collimator * half(17.0)
    waist = LAM * lens / (math.pi * collimator * half(9.5))
    return 2 * power_w / (math.pi * wide * 1000 * waist), wide, waist


PEAK, BEAM_Z, WAIST = beam()
RAYLEIGH = math.pi * WAIST**2 / LAM / 1000      # mm


def light(x, z):
    return np.exp(-2 * (z / BEAM_Z)**2) / np.sqrt(1 + (x / RAYLEIGH)**2)


# ---- scattering by a sphere ------------------------------------------------------------------------
MU = np.linspace(-1, 1, 2001)
NMAX = 260
_PI, _TAU = np.zeros((NMAX + 1, len(MU))), np.zeros((NMAX + 1, len(MU)))
_PI[1] = 1
for _n in range(2, NMAX + 1):
    _PI[_n] = ((2 * _n - 1) * MU * _PI[_n - 1] - _n * _PI[_n - 2]) / (_n - 1)
for _n in range(1, NMAX + 1):
    _TAU[_n] = _n * MU * _PI[_n] - (_n + 1) * _PI[_n - 1]


def amplitudes(x, m):
    """|S1|^2 and |S2|^2 at every MU (Bohren and Huffman)."""
    top = int(x + 4.05 * x**(1 / 3) + 2)
    mx, start = m * x, max(top, int(abs(m * x))) + 16
    log_d = np.zeros(start + 1, complex)
    for n in range(start, 0, -1):
        log_d[n - 1] = n / mx - 1 / (log_d[n] + n / mx)
    p0, p1, c0, c1 = math.cos(x), math.sin(x), -math.sin(x), math.cos(x)
    a, b = np.zeros(top, complex), np.zeros(top, complex)
    for n in range(1, top + 1):
        p, c = (2 * n - 1) / x * p1 - p0, (2 * n - 1) / x * c1 - c0
        xi, xi1 = p - 1j * c, p1 - 1j * c1
        t = log_d[n] / m + n / x
        a[n - 1] = (t * p - p1) / (t * xi - xi1)
        t = log_d[n] * m + n / x
        b[n - 1] = (t * p - p1) / (t * xi - xi1)
        p0, p1, c0, c1 = p1, p, c1, c
    n = np.arange(1, top + 1)
    f = (2 * n + 1) / (n * (n + 1))
    pi, tau = _PI[1:top + 1], _TAU[1:top + 1]
    return abs((f * a) @ pi + (f * b) @ tau)**2, abs((f * a) @ tau + (f * b) @ pi)**2


SIZES = np.geomspace(0.2, 44, 130)


def table(m):
    """Scattering averaged over +/-3% in size, so single ripples do not decide the answer."""
    return np.array([np.mean([amplitudes(math.pi * d * q / LAM, m) for q in (0.97, 0.99, 1.01, 1.03)], 0) for d in SIZES])


# ---- directions collected by the lens ----------------------------------------------------------------
_k = np.arange(60000) + 0.5
_c, _a = 1 - 2 * _k / len(_k), np.pi * (1 + 5**0.5) * _k
_s = np.sqrt(1 - _c * _c)
DIRS = np.column_stack([_c, _s * np.cos(_a), _s * np.sin(_a)])


def lens_rays(tilt=TILT, half=HALF):
    t = math.radians(tilt)
    axis, side = np.array([math.cos(t), 0, math.sin(t)]), np.array([math.sin(t), 0, -math.cos(t)])
    d = DIRS[DIRS @ axis > math.cos(math.radians(half))]
    return d, axis, side


def currents(tab, tilt=TILT, half=HALF, pol=1):
    """nA for a particle in the brightest spot, with all the lens light on the photodiodes."""
    d, _, _ = lens_rays(tilt, half)
    mu = d[:, 0]
    f = d[:, pol]**2 / np.maximum(1 - mu**2, 1e-12)
    j = np.rint((mu + 1) * 1000).astype(int)
    w = np.array([np.bincount(j, 1 - f, len(MU)), np.bincount(j, f, len(MU))])
    um2 = np.einsum("sam,am->s", tab, w) * 4 * math.pi / len(DIRS) / (2 * math.pi / LAM)**2
    return um2 * PEAK * LENS_T * RESP * 1e9


def at(y, d):
    return np.exp(np.interp(np.log(d), np.log(SIZES), np.log(y)))


# ---- how the light is shared between the photodiodes ----------------------------------------------------
def shares(pts, tab_row, mag, rays=1500):
    """Share of the lens light on each of 16 elements, for particles at pts (x, z)."""
    d, axis, side = lens_rays()
    mu = d[:, 0]
    f = d[:, 1]**2 / np.maximum(1 - mu**2, 1e-12)
    w = np.interp(mu, MU, tab_row[0]) * (1 - f) + np.interp(mu, MU, tab_row[1]) * f
    pick = rng.choice(len(d), rays, p=w / w.sum())
    d = d[pick]
    depth = d @ axis
    out = np.zeros((len(pts), 16))
    for i, (x, z) in enumerate(pts):
        p = np.array([x, 0, z])
        along = p @ axis
        u = p @ side - along * (d @ side) / depth + rng.normal(0, BLUR, rays)
        v = -along * d[:, 1] / depth + rng.normal(0, BLUR, rays)
        u, v = u * mag, v * mag
        k = np.floor(u / PITCH + 0.5).astype(int) + 7
        on = (abs(u - (k - 7) * PITCH) < WIDE / 2) & (abs(v) < TALL / 2) & (k >= 0) & (k < 16)
        out[i] = np.bincount(k[on], minlength=16) / rays
    return out


# ---- noise, as in light/analysis/instrument_model.py ------------------------------------------------------------
def noise_na(cap_pf, stray_uw, rf=499e3, cf=2e-12, rin_db=-130.0, ripple=0.0):
    f = np.logspace(3.3, 7, 4000)
    en = np.exp(np.interp(np.log(f), np.log([1e3, 1e4, 1e5, 1e8]), np.log([12e-9, 5.5e-9, 4.5e-9, 4.5e-9])))
    c, dc = (cap_pf + 11) * 1e-12, stray_uw * 1e-6 * RESP
    density = (4 * 1.381e-23 * 298 / rf + 2 * 1.602e-19 * (dc + 2e-9)
               + en**2 * (1 / rf**2 + (2 * math.pi * f * c)**2) + dc**2 * 10**(rin_db / 10))
    loop = 50e6 * cf / c
    var = np.trapezoid(density / (1 + (f * 2 * math.pi * rf * cf)**2) / (1 + (f / loop)**2) / (1 + (f / 640e3)**2), f)
    return math.sqrt(var * 1e18 + 0.07**2 + (ripple * dc * 1e9)**2)


# ---- particles in air --------------------------------------------------------------------------------------
def tau(d, rho=1000.0):
    kn = 0.132 / d
    return rho * (d * 1e-6)**2 * (1 + kn * (1.257 + 0.4 * np.exp(-1.1 / kn))) / (18 * 1.81e-5)


if __name__ == "__main__":
    tabs = {m: table(m) for m in (PSL, SULFATE, DUST)}
    print("1. Laser: %.0f mW at the jet, sheet half-widths %.2f mm x %.1f um, peak %.2e W/um2" % (
        0.95 * 65 * 0.97 * 0.92 * 0.98, BEAM_Z, WAIST, PEAK))
    print("   brightness at the slot's long edge %.0f%%, at its ends %.0f%%" % (100 * light(0, SLOT_Z / 2), 100 * light(SLOT_X / 2, 0)))
    width_us = 2 * WAIST / SPEED
    print("   pulse %.0f us (1/e2) at %.0f m/s" % (width_us, SPEED))

    print("\n2. Where the lens looks from. Largest drop: how far the signal falls back as size grows (1.00 is best)")
    print("   Other columns: same size but index 1.45, signal compared with PSL")
    for tilt in (45, 50, 55, 60, 70, 80, 90):
        i = {m: currents(t, tilt) for m, t in tabs.items()}
        y = i[PSL]
        print("   %2d deg: 0.3 um %.1f nA, 1 um %.0f nA, 40 um %.0f uA, largest drop %.2f / %.2f / %.2f, 1.45 at 0.5, 1, 2, 5, 20 um: %s" % (
            tilt, at(y, 0.3), at(y, 1), at(y, 40) / 1000, *[np.max(np.maximum.accumulate(v) / v) for v in i.values()],
            " ".join("%.2f" % (at(i[SULFATE], d) / at(y, d)) for d in (0.5, 1, 2, 5, 20))))

    cur = {m: currents(t) for m, t in tabs.items()}
    print("\n3. Signal at the brightest point, nA (PSL / index 1.45 / dust 1.52+0.003i)")
    for d in (0.3, 0.4, 0.5, 1, 2.5, 5, 10, 20, 40):
        print("   %5.1f um  %9.1f %9.1f %9.1f" % (d, *[at(cur[m], d) for m in tabs]))

    print("\n4. Noise of the summed three middle elements, nA (75 pF each, about 5 V bias), and 5-sigma size at average brightness")
    mean_light = light(0, np.linspace(-SLOT_Z / 2, SLOT_Z / 2, 41)).mean()
    fine = np.linspace(0.2, 0.6, 161)
    for label, kw in (("0.5 uW stray light", dict(stray_uw=0.5)), ("2 uW", dict(stray_uw=2)), ("5 uW", dict(stray_uw=5)),
                      ("2 uW and 0.2% laser flicker", dict(stray_uw=2, ripple=2e-3))):
        # stray light is given in total; the flicker is the same in all three, so it adds directly
        s = kw["stray_uw"] / 3
        n = noise_na(75, s) * math.sqrt(3)
        n = math.hypot(n, kw.get("ripple", 0) * kw["stray_uw"] * RESP * 1000)
        size = [fine[np.argmax(at(cur[m], fine) * mean_light * 0.85 > 5 * n)] for m in (PSL, SULFATE)]
        print("   %-28s %.2f nA   PSL %.2f um, index 1.45 %.2f um" % (label, n, *size))
    noise1 = noise_na(75, 2 / 3)
    # one low-gain amplifier on the pin shared by all 16 elements sees every particle in the slot
    noise_low = noise_na(1200, 2, rf=33e3, cf=5e-12)
    print("   shared pin, 33 kohm, 1200 pF: %.1f nA, full scale 3 V = %.0f uA" % (noise_low, 3 / 33e3 * 1e6))

    print("\n5. Small-particle zone: the middle element must be the brightest. Area should not change with size")
    results = {}
    for mag in (1.0, 2.0):
        pts = np.column_stack([rng.uniform(-SLOT_X / 2, SLOT_X / 2, 5000), rng.uniform(-SLOT_Z / 2, SLOT_Z / 2, 5000)])
        area = {}
        for d in (0.3, 0.35, 0.5, 1.0, 2.0, 5.0):
            sh = shares(pts, tabs[PSL][np.argmin(abs(SIZES - d))], mag, 500)
            sig = sh * at(cur[PSL], d) * light(*pts.T)[:, None]
            got = sig[:, 6:9] + rng.normal(0, noise1, (len(pts), 3))
            total = got.sum(1)
            box = SLOT_X * SLOT_Z / len(pts)
            ok = (total > 5 * noise1 * math.sqrt(3)) & (got.argmax(1) == 1)
            single = got[:, 1] > 5 * noise1 * math.sqrt(3)          # plain slit in front of one photodiode
            area[d] = (ok.sum() * box, single.sum() * box, np.median(total[ok]), np.subtract(*np.percentile(total[ok], [84, 16])) / 2)
        results[mag] = area
        print("   image x%.0f  size um:              " % mag + "  ".join("%5g" % d for d in area))
        print("      three elements, area mm2:    " + "  ".join("%5.2f" % v[0] for v in area.values()))
        print("      plain slit instead, mm2:     " + "  ".join("%5.2f" % v[1] for v in area.values()))
        print("      signal spread (half 16-84%): " + "  ".join("%4.0f%%" % (100 * v[3] / v[2]) for v in area.values()))
    MAG = 1.0          # twice the image halves the overlap but blurs the large-particle strip
    zone = results[MAG][1.0][0]

    print("\n6. Particles above about 1 um: total light from the whole slot, read on the shared pin")
    pts = np.column_stack([rng.uniform(-SLOT_X / 2, SLOT_X / 2, 3000), rng.uniform(-SLOT_Z / 2, SLOT_Z / 2, 3000)])
    for mag, d in ((1, 1.0), (1, 2.5), (1, 10.0), (1, 30.0), (2, 10.0)):
        sh = shares(pts, tabs[PSL][np.argmin(abs(SIZES - d))], mag, 400)
        # The sheet is thicker away from its focus, so pulses there are lower but longer. Pulse area cancels that,
        # but adds the spread in air speed (12% assumed).
        height = sh.sum(1) * light(*pts.T) * at(cur[PSL], d) + rng.normal(0, noise_low, len(pts))
        tot = height * np.sqrt(1 + (pts[:, 0] / RAYLEIGH)**2) / np.clip(rng.normal(1, 0.12, len(pts)), 0.5, 2)
        p, q, r = np.percentile(height, [16, 50, 84])
        a, m, b = np.percentile(tot, [16, 50, 84])
        slope = math.log(at(cur[PSL], d * 1.3) / at(cur[PSL], d / 1.3)) / math.log(1.69)
        print("   image x%d %5.1f um: middle signal %.0f nA, spread by height %.0f%%, by pulse area %.0f%%, so about %.0f%% in size" % (
            mag, d, q, 50 * (r - p) / q, 50 * (b - a) / m, 50 * (b - a) / m / slope))

    print("\n7. Reported size with a PSL calibration, percent error")
    mono = np.maximum.accumulate(cur[PSL]) * (1 + 1e-9 * np.arange(len(SIZES)))
    for m, name in ((SULFATE, "index 1.45"), (DUST, "dust 1.52+0.003i")):
        print("   %-18s " % name + "  ".join("%g um %+.0f" % (d, 100 * (math.exp(np.interp(math.log(at(cur[m], d)), np.log(mono), np.log(SIZES))) / d - 1))
                                             for d in (0.3, 0.5, 1, 2, 5, 10, 20, 30)))

    print("\n8. Air through the light")
    flow = SLOT_X * SLOT_Z * SPEED                     # cm3/s, since mm2 x m/s = cm3/s
    small = zone * SPEED
    print("   whole slot %.1f cm3/s (%.2f L/min); small-particle zone %.2f mm2, %.1f cm3/s (%.2f L/min)" % (flow, flow * 0.06, zone, small, small * 0.06))
    for n in (100, 300, 600, 1000, 2000):
        # overlap matters over the three elements that decide, about three zones wide
        hit = 1 - math.exp(-n * 3 * small * 1.5 * width_us * 1e-6)
        print("   %5d particles/cm3 above 0.3 um: %.1f%% of pulses touched by another" % (n, 100 * hit))
    for name, conc in (("10 um and up at 0.01 /cm3", 0.01), ("at 0.001 /cm3", 0.001)):
        c = conc * 0.7 * flow * 60
        print("   %s: %.1f counted a minute, so +/-%.0f%% in 10 minutes" % (name, c, 100 / math.sqrt(10 * c)))

    print("\n9. Concentration from time in the light: C = sum of crossing times / (run time x lit volume)")
    truth, lit = 100.0, zone * 2 * WAIST * 1e-6         # particles/cm3, cm3 with 1/e2 thickness
    for v in (2.0, 4.0, 6.0):
        n = rng.poisson(truth * zone * v * 60)          # one minute
        speeds = v * rng.triangular(0.5, 1.1, 1.3, min(n, 3000))
        speeds *= v / speeds.mean()
        w = np.empty(len(speeds))
        t = np.arange(-40, 41.0)
        for i, u in enumerate(speeds):                  # 1 sample/us, signal 20 times the noise
            s = WAIST / u
            y = np.exp(-2 * ((t - rng.uniform(-.5, .5)) / s)**2) + rng.normal(0, 0.05, len(t))
            k = y.argmax()
            use = np.flatnonzero(y > 0.3)
            use = use[abs(use - k) < 3 * s]
            q = np.polyfit(t[use], np.log(y[use]), 2, w=y[use])
            w[i] = 2 * math.sqrt(-2 / q[0]) if q[0] < 0 else np.nan
        bad = np.isnan(w).mean()
        est = np.nanmean(w) * 1e-6 * n / (60 * lit)
        true_area = truth * np.mean(speeds) * np.mean(1 / speeds)
        assumed = n / (zone * 4.0 * 60)
        print("   air at %.0f m/s: true %.0f, from time in light %.0f, assuming 4 m/s %.0f /cm3 (%.1f%% of fits failed)" % (v, true_area, est, assumed, 100 * bad))

    print("\n10. Pressure, inlet slot 40 mm tall")
    for h in (SLOT_Z,):
        visc = 12 * 1.81e-5 * 0.040 * SPEED / (h * 1e-3)**2
        kin = 1.5 * 0.5 * 1.2 * SPEED**2
        print("   %.1f mm slot: friction %.0f Pa + getting up to speed %.0f Pa = %.0f Pa. Blower gives 140 Pa at zero flow" % (h, visc, kin, visc + kin))
    bore = math.sqrt(4 * SLOT_X * SLOT_Z / math.pi)
    print("   still air, largest size drawn in properly (Agarwal and Liu): %.0f um at density 1, %.0f um at density 2.6" % tuple(
        next(d for d in np.arange(60, 1, -0.5) if 20 * tau(d, r)**2 * 9.81 * 1000 < bore) for r in (1000, 2600)))
    print("   share drawn in with a level wind across the slot (Hangal and Willeke, density 1; rough for a slot)")
    for wind in (2.0, 4.0, 8.0):
        row = []
        for d in (2.5, 5, 10, 20):
            stk = tau(d) * wind / (bore * 1e-3)
            row.append("%g um %.0f%%" % (d, 100 * max(0, 1 - 3 * stk**math.sqrt(SPEED / wind))))
        print("      %.0f m/s: " % wind + "  ".join(row))
    print("   stopping distance at %.0f m/s: 10 um %.1f mm, 40 um %.0f mm" % (SPEED, tau(10) * SPEED * 1000, tau(40) * SPEED * 1000))

    print("\n11. Wind head: two rings of upright rods under a cap (rough: textbook screen and rod formulas)")
    rod, open_share, rings = 3.0, 0.45, 2
    k = 0.7 * (1 - open_share**2) / open_share**2                    # pressure loss of one ring of rods
    inside = 1 / (1 + 2 * rings * k / 4)                             # wind goes in and out through every ring
    for wind in (2.0, 4.0, 8.0):
        row = []
        for d in (2.5, 5, 10, 20):
            s = tau(d) * wind * inside / open_share / (rod / 2 * 1e-3)
            hit = s**3 / (s**3 + 0.77 * s**2 + 0.22)                 # share caught by a rod in its path
            through = (1 - (1 - open_share) * hit)**rings
            stk = tau(d) * wind * inside / (bore * 1e-3)
            row.append("%g um %.0f%%" % (d, 100 * through * max(0, 1 - 3 * stk**math.sqrt(SPEED / (wind * inside)))))
        print("      %.0f m/s outside, %.1f inside: " % (wind, wind * inside) + "  ".join(row))

    with open(HERE / "pulse_height_table.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["diameter_um", "psl_nA", "index_1.45_nA", "dust_1.52_0.003i_nA"])
        for i, d in enumerate(SIZES):
            w.writerow(["%.4f" % d] + ["%.4g" % cur[m][i] for m in tabs])
