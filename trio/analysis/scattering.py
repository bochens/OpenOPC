"""Light reaching each detector, for homogeneous spheres.

Detector openings and polarisation weights come from the sizedistmerge
package. The Mie sum here is a matrix version of the same calculation, so a
whole table of sizes and refractive indices takes seconds. check_against_
sizedistmerge() compares the two.

Axes: laser along z, electric field along x. "side" detectors sit in the y-z
plane (across the field). The air jet runs along x. The "tilt" detector is also at 90
degrees to the laser, 35 degrees away from the jet, so it looks partly along
the field and still clears the nozzle.
"""
import numpy as np
from sizedistmerge.optical_geometry import (
    CollectionChannel, CollectionCone, IncidentBeam, OpticalSetup,
    channel_azimuth_weights)

BEAM = IncidentBeam()
WAVELENGTHS = (405, 638, 850)
THETA = np.deg2rad(np.arange(8.0, 172.01, 0.25))


def _cone(angle, half, plane="side"):
    t = np.deg2rad(angle)
    f = np.deg2rad(35)
    axis = (0, np.sin(t), np.cos(t)) if plane == "side" else (
        np.sin(t)*np.cos(f), -np.sin(t)*np.sin(f), np.cos(t))
    return CollectionCone(axis, half)


def _ring(inner, outer, backward=False):
    axis = (0, 0, -1) if backward else (0, 0, 1)
    return (CollectionCone(axis, outer),), (CollectionCone(axis, inner),)


CHANNELS = {
    "wide": CollectionChannel("wide", (_cone(90, 46),)),       # like version 1
    "fwd": CollectionChannel("fwd", *_ring(12, 30)),
    "a45": CollectionChannel("a45", (_cone(45, 12),)),
    "a70": CollectionChannel("a70", (_cone(70, 12),)),
    "a90": CollectionChannel("a90", (_cone(90, 12),)),
    "a110": CollectionChannel("a110", (_cone(110, 12),)),
    "a135": CollectionChannel("a135", (_cone(135, 12),)),
    "back": CollectionChannel("back", *_ring(12, 30, True)),
    "tilt": CollectionChannel("tilt", (_cone(90, 12, "tilt"),)),
}
NAMES = list(CHANNELS)


def theta_weights(theta=THETA):
    """Weights W1, W2 so that C = sum(|S1|^2 W1 + |S2|^2 W2) / k^2."""
    dt = np.gradient(theta)
    dt[[0, -1]] = (theta[1] - theta[0]) / 2
    rows1, rows2 = [], []
    for ch in CHANNELS.values():
        _, perp, par = channel_azimuth_weights(theta, BEAM, ch)
        rows1.append(perp * np.sin(theta) * dt)
        rows2.append(par * np.sin(theta) * dt)
    return np.array(rows1), np.array(rows2)


def angular_functions(nmax, mu):
    pi = np.zeros((nmax + 1, mu.size)); tau = np.zeros_like(pi)
    pi[1] = 1
    for n in range(2, nmax + 1):
        pi[n] = ((2*n-1)*mu*pi[n-1] - n*pi[n-2]) / (n-1)
    for n in range(1, nmax + 1):
        tau[n] = n*mu*pi[n] - (n+1)*pi[n-1]
    return pi[1:], tau[1:]


def mie_ab(x, m):
    """Mie coefficients for one size parameter and an array of indices."""
    m = np.atleast_1d(m).astype(complex)
    nmax = int(np.ceil(x + 4.05*x**(1/3) + 2))
    start = int(max(nmax, np.max(np.abs(m))*x) + 16)
    d = np.zeros((start + 1, m.size), complex)
    mx = m*x
    for n in range(start, 0, -1):
        d[n-1] = n/mx - 1/(d[n] + n/mx)
    psi0, psi1 = np.cos(x), np.sin(x)
    chi0, chi1 = -np.sin(x), np.cos(x)
    a = np.zeros((m.size, nmax), complex); b = np.zeros_like(a)
    for n in range(1, nmax + 1):
        psi = (2*n-1)*psi1/x - psi0
        chi = (2*n-1)*chi1/x - chi0
        xi, xi1 = psi - 1j*chi, psi1 - 1j*chi1
        t = d[n]/m + n/x
        a[:, n-1] = (t*psi - psi1)/(t*xi - xi1)
        t = d[n]*m + n/x
        b[:, n-1] = (t*psi - psi1)/(t*xi - xi1)
        psi0, psi1, chi0, chi1 = psi1, psi, chi1, chi
    return a, b


def coated_ab(x, y, m1, m2):
    """Coated ball (Bohren and Huffman, eq. 8.2). x core, y whole particle."""
    from scipy.special import spherical_jn as jn, spherical_yn as yn
    n = np.arange(1, int(np.ceil(y + 4.05*y**(1/3) + 2)) + 1)
    psi = lambda z: z*jn(n, z)
    dpsi = lambda z: jn(n, z) + z*jn(n, z, True)
    chi = lambda z: -z*yn(n, z)
    dchi = lambda z: -(yn(n, z) + z*yn(n, z, True))
    m = m2/m1; xi = psi(y) - 1j*chi(y); dxi = dpsi(y) - 1j*dchi(y)
    p, dp, c, dc = psi(m2*x), dpsi(m2*x), chi(m2*x), dchi(m2*x)
    q, dq = psi(m1*x), dpsi(m1*x)
    A = (m*p*dq - dp*q)/(m*c*dq - dc*q)
    B = (m*q*dp - p*dq)/(m*dc*q - dq*c)
    P, dP, C, dC = psi(m2*y), dpsi(m2*y), chi(m2*y), dchi(m2*y)
    f, df = P - A*C, dP - A*dC
    a = (psi(y)*df - m2*dpsi(y)*f)/(xi*df - m2*dxi*f)
    f, df = P - B*C, dP - B*dC
    b = (m2*psi(y)*df - dpsi(y)*f)/(m2*xi*df - dxi*f)
    return a[None], b[None]


def collected_coated(core_um, diameter_um, m1, m2, wavelength_nm, w1, w2, pi, tau):
    k = 2*np.pi/(wavelength_nm*1e-3)
    s1, s2 = amplitudes(*coated_ab(k*core_um/2, k*diameter_um/2, complex(m1), complex(m2)), pi, tau)
    return ((abs(s1)**2 @ w1.T + abs(s2)**2 @ w2.T)/k**2)[0]


def amplitudes(a, b, pi, tau):
    n = np.arange(1, a.shape[1] + 1)
    c = (2*n + 1)/(n*(n + 1))
    p, t = pi[:n.size], tau[:n.size]
    return (a*c) @ p + (b*c) @ t, (a*c) @ t + (b*c) @ p


def collected(diameter_um, m, wavelength_nm, w1, w2, pi, tau):
    """Collected cross-section, um^2, shape (materials, channels)."""
    k = 2*np.pi/(wavelength_nm*1e-3)
    s1, s2 = amplitudes(*mie_ab(k*diameter_um/2, m), pi, tau)
    return (abs(s1)**2 @ w1.T + abs(s2)**2 @ w2.T)/k**2


def check_against_sizedistmerge():
    from sizedistmerge.optical_diameter import setup_csca
    w1, w2 = theta_weights(); pi, tau = angular_functions(120, np.cos(THETA))
    worst = 0
    for wl in WAVELENGTHS:
        setup = OpticalSetup(wl, (BEAM,), tuple(CHANNELS.values()))
        for d in (0.15, 0.5, 1.3, 5.0):
            for m in (1.45 - 0j, 1.6 - 0.05j, 1.75 - 0.5j):
                mine = collected(d, np.conj(m), wl, w1, w2, pi, tau)[0]
                ref = setup_csca(d*1000, m, setup)
                ref = np.array([ref[c][0] for c in NAMES])
                worst = max(worst, np.max(abs(mine/ref - 1)))
    return worst


if __name__ == "__main__":
    w = (*theta_weights(), *angular_functions(80, np.cos(THETA)))
    a = collected_coated(.3, .7, 1.5 + .02j, 1.5 + .02j, 405, *w); b = collected(.7, 1.5 + .02j, 405, *w)[0]
    print(f"coated ball with equal core and shell against plain ball: {100*np.max(abs(a/b - 1)):.1e}%")
    print(f"largest difference from sizedistmerge: {100*check_against_sizedistmerge():.2f}%")
