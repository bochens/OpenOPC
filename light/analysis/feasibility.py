#!/usr/bin/env python3
"""Feasibility check for the OpenOPC optical and counting layout.

Scattering comes from the sizedistmerge package (setup_csca), which
integrates polarised Mie scattering over a stated collection cone. This file
adds what that package leaves out: how much mirror light lands on the
photodiode, laser and detector losses, electronic noise, and particle overlap.

Axes for the ray trace: laser along +x, polarisation and sample jet along y,
mirror axis along z. The particle is at the origin, the mirror vertex is at
z = -vertex_mm and the photodiode faces it at z = +detector_mm.
"""
import numpy as np
from sizedistmerge.optical_diameter import make_monotone_sigma_interpolator, setup_csca
from sizedistmerge.optical_geometry import (
    CollectionChannel, CollectionCone, IncidentBeam, OpticalSetup)

WAVELENGTH_NM = 658.0
PSL = 1.59 + 0j              # polystyrene latex, used for calibration
MIRROR_R = 20.0              # mm, radius of curvature, Edmund 43-464
MIRROR_CLEAR_RADIUS = 11.25  # mm, 90% clear aperture of a 25 mm mirror
MIRROR_REFLECT = 0.85        # supplier's average, 400-700 nm
WINDOW_T = 0.92
NOZZLE_T = 0.84              # light left after the two air nozzles' shadow, from a
                             # ray trace: 3.2 mm tubes ending 2.5 mm from the beam
RESP = 0.334                 # A/W, lower than a typical silicon photodiode
Q = 1.602e-19
KT = 1.381e-23 * 298


def cone_setup(cone):
    """Beam along z, polarised along x, collection axis along y."""
    return OpticalSetup(
        wavelength_nm=WAVELENGTH_NM,
        beams=(IncidentBeam(direction=(0, 0, 1), polarization=(1, 0, 0)),),
        channels=(CollectionChannel("Collection", (cone,)),))


def mirror_cone(vertex_mm):
    """Directions from the jet centre that meet the mirror's clear aperture."""
    sag = MIRROR_R - np.sqrt(MIRROR_R**2 - MIRROR_CLEAR_RADIUS**2)
    half = np.degrees(np.arctan2(MIRROR_CLEAR_RADIUS, vertex_mm - sag))
    return CollectionCone((0, 1, 0), half)


def sigma_um2(d_um, cone, index=PSL):
    return setup_csca(np.atleast_1d(d_um) * 1000., index, cone_setup(cone))["Collection"]


def directions(n=60_000, seed=1):
    """Uniform random directions over the full sphere."""
    v = np.random.default_rng(seed).normal(size=(n, 3))
    return v / np.linalg.norm(v, axis=1)[:, None]


def trace(dirs, vertex_mm, detector_mm, det_half=1.8, src=(0, 0, 0)):
    """Return masks (hits mirror, hits mirror then detector)."""
    src = np.broadcast_to(np.asarray(src, float), dirs.shape)
    centre = np.array([0, 0, MIRROR_R - vertex_mm])
    oc = src - centre
    b = np.sum(oc * dirs, 1)
    t = -b + np.sqrt(b**2 - np.sum(oc**2, 1) + MIRROR_R**2)
    p = src + t[:, None] * dirs
    on = (p[:, 2] < centre[2]) & (np.hypot(p[:, 0], p[:, 1]) < MIRROR_CLEAR_RADIUS)
    n = (centre - p) / MIRROR_R
    r = dirs - 2 * np.sum(dirs * n, 1)[:, None] * n
    with np.errstate(divide="ignore", invalid="ignore"):
        q = p + ((detector_mm - p[:, 2]) / r[:, 2])[:, None] * r
    hit = on & (r[:, 2] > 0) & (abs(q[:, 0]) < det_half) & (abs(q[:, 1]) < det_half)
    return on, hit


def jet_sources(n, radius_mm, seed=2):
    """Points spread over the disc where the jet crosses the laser sheet."""
    rng = np.random.default_rng(seed)
    r, a = radius_mm * np.sqrt(rng.random(n)), 2 * np.pi * rng.random(n)
    return np.column_stack([r * np.cos(a), np.zeros(n), r * np.sin(a)])


def noise_A(rf, bw_hz, cap_F, stray_W, rin_db=-125):
    """RMS input current noise, [Johnson, amplifier, shot, laser, total].

    Amplifier voltage noise is a curve through the two OPA380 datasheet
    points (67 nV/rtHz at 10 kHz, 5.8 nV/rtHz above 1 MHz). rin_db is an
    assumed laser intensity noise in dB/Hz. Measure it before trusting it.
    """
    enb = 1.57 * bw_hz
    i_stray = stray_W * RESP
    johnson = 4 * KT / rf * enb
    f = np.linspace(1e3, enb, 4000)
    en2 = (5.8e-9)**2 + (67e-9)**2 * 1e4 / f
    amp = np.trapezoid(en2 * (2 * np.pi * f * cap_F)**2, f)
    shot = 2 * Q * (i_stray + 1e-9) * enb
    rin = i_stray**2 * 10**(rin_db / 10) * enb
    return np.sqrt([johnson, amp, shot, rin, johnson + amp + shot + rin])


if __name__ == "__main__":
    dirs = directions()
    jet = jet_sources(len(dirs), 0.4)
    print("1. Share of mirror light on the photodiode, 0.8 mm jet, before nozzle shadow")
    for name, v, z, half in (("CAD layout, FDS100", 12, 29, 1.8),
                             ("CAD layout, BPW34", 12, 29, 1.32),
                             ("proposed, FDS100", 14.3, 17, 1.8),
                             ("proposed, BPW34", 14.3, 17, 1.32)):
        on, hit = trace(dirs, v, z, half, jet)
        cone = mirror_cone(v)
        print("   %-20s cone %.1f deg  %4.0f%%  0.5 um PSL: %.4f um2"
              % (name, cone.half_angle_deg, 100 * hit.sum() / on.sum(),
                 sigma_um2(0.5, cone)[0] * hit.sum() / on.sum()))
    share = hit.sum() / on.sum()          # proposed layout, used below

    # Gaussian sheet: 1/e2 half-widths 1.0 mm (across jet) by 20 um (along flow)
    peak = 2 * 0.050 / (np.pi * 1000 * 20)          # W/um2, 50 mW at the jet
    gain = peak * share * NOZZLE_T * MIRROR_REFLECT * WINDOW_T * RESP
    print("\n2. Photocurrent at %.2e W/um2" % peak)
    for d in (.2, .25, .3, .35, .4, .5, .7, 1, 2, 3, 5, 10):
        print("   %5.2f um  %8.2f nA" % (d, sigma_um2(d, cone)[0] * gain * 1e9))

    print("\n3. Noise (nA rms: Johnson, amplifier, shot, laser, total) and 5-sigma size")
    grid = np.linspace(.12, 1.2, 109)
    sig = {"PSL 1.59": sigma_um2(grid, cone) * gain,
           "1.45": sigma_um2(grid, cone, 1.45 + 0j) * gain}
    for name, rf, bw in (("100k/1pF (schematic)", 1e5, 1.59e6), ("1M/1pF", 1e6, 1.59e5)):
        for stray in (1e-6, 1e-5, 1e-4):
            nz = noise_A(rf, bw, 60e-12, stray * .05)
            sizes = ", ".join("%s: %.2f um" % (k, grid[np.argmax(v > 5 * nz[-1])]) for k, v in sig.items())
            print("   %-21s stray %.0e of 50 mW:" % (name, stray), np.round(nz * 1e9, 3), sizes)
    # Bare photodiode 5 mm from the jet: a cone with the same solid angle
    near = (dirs[:, 2] > 0) & np.all(abs(dirs[:, :2] * 5) < 1.32 * abs(dirs[:, 2:]), axis=1)
    bare = CollectionCone.from_solid_angle((0, 1, 0), 4 * np.pi * near.mean())
    nz = noise_A(1e6, 1.59e5, 60e-12, 1e-5 * .05)[-1]
    s0 = sigma_um2(grid, bare) * peak * WINDOW_T * RESP
    print("   no mirror, BPW34 5 mm from the jet: PSL %.2f um" % grid[np.argmax(s0 > 5 * nz)])

    print("\n4. Flow and overlap, 0.8 mm jet, 40 um thick sheet")
    area = np.pi * .04**2
    for q in (1., 3., 5.):
        v = q / area
        t = 40e-4 / v
        print("   %.0f cm3/s: %.1f m/s, transit %.1f us, 5%% overlap at %.0f /cm3 ideal, %.0f with 4x dead time"
              % (q, v / 100, t * 1e6, .0513 / (q * t), .0513 / (q * 4 * t)))

    print("\n5. Size read on a PSL scale for a particle of index 1.45")
    D = np.geomspace(.2, 12, 600)
    ref, alt = sigma_um2(D, cone), sigma_um2(D, cone, 1.45 + 0j)
    falls = D[1:][np.diff(ref) < 0]
    print("   raw signal first falls with size at %.2f um" % falls[0])
    to_signal, _ = make_monotone_sigma_interpolator(D * 1000, alt, response_bins=50)
    _, to_size = make_monotone_sigma_interpolator(D * 1000, ref, response_bins=50)
    for d in (.3, .5, 1., 2., 5.):
        print("   %.1f um reads as %.2f um" % (d, float(np.ravel(to_size(to_signal(np.array([d * 1000.]))))[0]) / 1000))
