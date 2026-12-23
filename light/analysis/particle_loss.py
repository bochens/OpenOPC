#!/usr/bin/env python3
"""Particle loss from the inlet to the laser, and focusing by the clean-air nozzle.

Compares an 18 gauge needle inlet with a 1/8 inch steel tube whose sample is squeezed to
0.8 mm by clean air. Only numpy is needed. These are estimates, not measurements.

Loss formulas: von der Weiden et al. 2009, doi:10.5194/amt-2-479-2009. Published versions of the
contraction formula differ by a factor of 2 in the Stokes number, so both results are given.
Nozzle flow: steady laminar boundary-layer equations, marched along the nozzle. This assumes a
slender, straight and centred nozzle with even clean air. Particles feel Stokes drag and gravity.
"""
import numpy as np

RHO, MU, G, PATH = 1.2, 1.81e-5, 9.81, 0.066     # air, SI units, mean free path in um
NU = MU / RHO
SAMPLE = 1.0e-6                                   # m3/s
SIZES = (0.3, 0.5, 1.0, 3.0, 5.0, 10.0)           # um, density 1000 kg/m3


def tau(d):
    kn = 2 * PATH / d
    slip = 1 + kn * (1.257 + 0.4 * np.exp(-1.1 / kn))
    return 1000 * (d * 1e-6)**2 * slip / (18 * MU)


def speed(bore):
    return SAMPLE / (np.pi / 4 * (bore * 1e-3)**2)


def contraction(d, big, small, half_angle):
    """Lowest and highest estimate of the share lost where the bore narrows."""
    stk = tau(d) * speed(small) / (small * 1e-3) * (1 - (small / big)**2)
    x = stk / (3.14 * np.exp(-0.0185 * half_angle))
    return tuple(1 / (1 + (k * x)**-1.24) for k in (1, 2))


def settling(d, bore, length):
    """Share lost by settling in a horizontal tube with laminar flow."""
    e = 0.75 * length / bore * tau(d) * G / speed(bore)
    if e >= 1:
        return 1.0
    c = e**(1 / 3)
    s = np.sqrt(1 - e**(2 / 3))
    return 2 / np.pi * (2 * e * s - c * s + np.arcsin(c))


def diffusion(d, bore, length):
    kn = 2 * PATH / d
    slip = 1 + kn * (1.257 + 0.4 * np.exp(-1.1 / kn))
    diff = 1.38e-23 * 293 * slip / (3 * np.pi * MU * d * 1e-6)
    xi = np.pi * diff * length * 1e-3 / SAMPLE
    return 2.56 * xi**(2 / 3) - 1.2 * xi - 0.177 * xi**(4 / 3)


# Nozzle bore, mm: straight tip, then a cone up to the end of the sample tube.
TIP_R, TIP_TOP, TUBE_END, TUBE_END_R = 0.85, 12.0, 24.0, 3.4
TIP_END, TUBE_ID, TUBE_OD = 2.5, 1.75, 3.18


def bore_radius(z):
    z = np.asarray(z, float)
    return np.where(z > TIP_TOP, TIP_R + (z - TIP_TOP) * (TUBE_END_R - TIP_R) / (TUBE_END - TIP_TOP), TIP_R)


def nozzle_flow(sheath, cells=240, steps=1500):
    """Radius of each streamline and its speed at each height, from the tube end to the tip."""
    r0 = np.linspace(0, TUBE_END_R, 4000) * 1e-3
    a, b, c = TUBE_ID / 2e3, TUBE_OD / 2e3, TUBE_END_R * 1e-3
    inner = 2 * SAMPLE / (np.pi * a**2) * (1 - (r0 / a)**2)
    ring = np.where(r0 > b, (c**2 - r0**2) - (c**2 - b**2) * np.log(c / np.maximum(r0, b)) / np.log(c / b), 0)
    ring = np.maximum(ring, 0)
    ring *= sheath / np.trapezoid(2 * np.pi * r0 * ring, r0)
    u0 = np.where(r0 < a, inner, ring)
    psi0 = np.concatenate([[0], np.cumsum((r0[1:] * u0[1:] + r0[:-1] * u0[:-1]) / 2 * np.diff(r0))])
    total = (SAMPLE + sheath) / (2 * np.pi)
    psi = total * (1 - (1 - np.linspace(0, 1, cells + 1))**1.5)
    # The wall wake of the sample tube starts at a small speed, so streamlines stay in order.
    grow = psi0 * total / psi0[-1] + np.arange(len(psi0)) * 1e-18
    e = np.maximum(np.interp(psi, grow, u0), 0.02)**2 / 2
    e[-1] = 0
    zs = np.linspace(TUBE_END, TIP_END, steps + 1)
    dz = (zs[0] - zs[1]) * 1e-3
    d = np.diff(psi)

    def radii(e):
        u = np.sqrt(2 * np.maximum(e, 1e-12))
        return np.sqrt(np.concatenate([[0], np.cumsum(4 * d / (u[1:] + u[:-1]))]))

    out_r, out_u = [], []
    for k, z in enumerate(zs):
        area = (bore_radius(z) * 1e-3)**2
        lo, hi = -2.0 * e.max() - 50, 2.0 * e.max() + 50
        for _ in range(50):                       # pressure change that fills the bore exactly
            m = (lo + hi) / 2
            t = e + m
            t[-1] = 0
            if t[:-1].min() < 1e-6 or radii(t)[-1]**2 > area:
                lo = m
            else:
                hi = m
        e = e + hi
        e[-1] = 0
        r, u = radii(e), np.sqrt(2 * np.maximum(e, 1e-12))
        out_r.append(r)
        out_u.append(u)
        # Viscosity, solved implicitly.
        rm = ((r[1:] + r[:-1]) / 2)**2
        lower, main, upper = np.zeros(cells + 1), np.ones(cells + 1), np.zeros(cells + 1)
        width = (d[1:] + d[:-1]) / 2
        w = NU * u[1:-1] * dz / width
        lower[1:-1], upper[1:-1] = -w * rm[:-1] / d[:-1], -w * rm[1:] / d[1:]
        main[1:-1] = 1 - lower[1:-1] - upper[1:-1]
        g = NU * u[0] * dz / (d[0] / 2) * rm[0] / d[0]
        main[0], upper[0] = 1 + g, -g
        A = np.diag(main) + np.diag(upper[:-1], 1) + np.diag(lower[1:], -1)
        e = np.linalg.solve(A, e)
        e[-1] = 0
    return zs, psi, np.array(out_r), np.array(out_u)


def track(d, flow, start):
    """Radius (mm) and speed (m/s) at the beam, and nearest approach to the nozzle wall (mm)."""
    zs, psi, R, U = flow
    t = tau(d)
    dz = (zs[0] - zs[1]) * 1e-3
    r, w = start * 1e-3, np.interp(start * 1e-3, R[0], U[0]) + t * G
    v, near = 0.0, 9.0
    for k in range(len(zs) - 1):
        u = np.interp(r, R[k], U[k])
        same = np.interp(r, R[k], psi)
        drift = (np.interp(same, psi, R[k + 1]) - np.interp(same, psi, R[k])) / dz * u
        dt = dz / w
        f = np.exp(-dt / t)
        v = drift + (v - drift) * f
        w = u + t * G + (w - u - t * G) * f
        r = abs(r + v * dt)
        near = min(near, bore_radius(zs[k + 1]) - r * 1e3)
    r += v * min(t, TIP_END * 1e-3 / w)           # drift left over between the tip and the beam
    return r * 1e3, w, near


if __name__ == "__main__":
    print("1. Share lost before the beam, percent (vertical tubes, grounded steel)")
    print("   size um   needle: hub to 0.84 mm bore   hose fitting: 4.93 mm tube, smooth cone, 1.75 mm tube   steel tube on its own")
    for s in SIZES:
        a = contraction(s, 4.0, 0.84, 27)
        b = contraction(s, 4.93, TUBE_ID, 12.8)
        da, db = diffusion(s, 0.84, 50), diffusion(s, TUBE_ID, 17.4)
        print("   %7.1f   %11.1f to %4.1f   %33.1f to %4.1f   %27.2f" % (
            s, 100 * (a[0] + da), 100 * (a[1] + da), 100 * (b[0] + db), 100 * (b[1] + db), 100 * db))
    print("\n2. Share lost by settling per 10 cm of level tubing, percent")
    for bore in (TUBE_ID, 3.2, 4.8):
        print("   %.2f mm bore: " % bore + "  ".join("%g um %.1f" % (s, 100 * settling(s, bore, 100)) for s in SIZES))
    print("\n3. Clean-air nozzle, %.1f mm bore tip: sample at the laser" % (2 * TIP_R))
    edge = TUBE_ID / 2 * 0.98
    for sheath in (1.5, 2.0, 2.5, 3.0, 4.0):
        flow = nozzle_flow(sheath * 1e-6)
        zs, psi, R, U = flow
        r_air = np.interp(SAMPLE / (2 * np.pi), psi, R[-1]) * 1e3
        slow, fast = np.interp(r_air * 1e-3, R[-1], U[-1]), U[-1][0]
        far = [track(s, flow, edge) for s in SIZES]
        print("   clean air %.1f cm3/s: sample %.2f mm wide, %.2f to %.2f m/s" % (sheath, 2 * r_air, slow, fast))
        print("      outermost particle, width mm: " + "  ".join("%g um %.2f" % (s, 2 * f[0]) for s, f in zip(SIZES, far)))
        print("      nearest any gets to the wall: %.2f mm" % min(f[2] for f in far))
