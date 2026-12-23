"""Light scattered by a sphere, and the share of it that a detector catches.

One Mie code for every instrument. `python scatter.py` checks it against a published
example, the small-particle limit and a separate package.

Directions: the laser runs along +x. Every other direction is given in the instrument's
own axes. Sizes in um, wavelengths in nm, cross-sections in um2.
"""
import math

import numpy as np

STEP = 0.5                                             # degrees between angles
EDGES = np.radians(np.arange(0, 180 + STEP / 2, STEP))
THETA = (EDGES[1:] + EDGES[:-1]) / 2
_pi, _tau = None, None


def _angles(nmax):
    """The two angle functions of the Mie sum, for THETA."""
    global _pi, _tau
    if _pi is None or len(_pi) < nmax:
        mu = np.cos(THETA)
        p = np.zeros((nmax + 1, len(mu)))
        p[1] = 1
        for n in range(2, nmax + 1):
            p[n] = ((2 * n - 1) * mu * p[n - 1] - n * p[n - 2]) / (n - 1)
        n = np.arange(1, nmax + 1)[:, None]
        _pi, _tau = p[1:], n * mu * p[1:] - (n + 1) * p[:-1]
    return _pi[:nmax], _tau[:nmax]


def coefficients(x, m):
    """Mie a_n and b_n [index][n] for size parameter x. m = n + ik, k positive for absorption."""
    m = np.atleast_1d(np.asarray(m, complex))
    nmax = int(math.ceil(x + 4.05 * x**(1 / 3) + 2))
    top = int(max(nmax, np.abs(m).max() * x) + 16)
    mx = m * x
    d = np.zeros((top + 1, len(m)), complex)
    for n in range(top, 0, -1):                        # downwards, the stable direction
        d[n - 1] = n / mx - 1 / (d[n] + n / mx)
    a, b = np.zeros((len(m), nmax), complex), np.zeros((len(m), nmax), complex)
    psi0, psi1, chi0, chi1 = math.cos(x), math.sin(x), -math.sin(x), math.cos(x)
    for n in range(1, nmax + 1):
        psi = (2 * n - 1) * psi1 / x - psi0
        chi = (2 * n - 1) * chi1 / x - chi0
        xi, xi1 = psi - 1j * chi, psi1 - 1j * chi1
        t = d[n] / m + n / x
        a[:, n - 1] = (t * psi - psi1) / (t * xi - xi1)
        t = d[n] * m + n / x
        b[:, n - 1] = (t * psi - psi1) / (t * xi - xi1)
        psi0, psi1, chi0, chi1 = psi1, psi, chi1, chi
    return a, b


def intensities(d_um, m, nm):
    """|S1|^2 and |S2|^2 at THETA, [index][angle]. S1 is for light polarised across the plane of view."""
    a, b = coefficients(math.pi * d_um / (nm * 1e-3), m)
    p, t = _angles(a.shape[1])
    n = np.arange(1, a.shape[1] + 1)
    c = (2 * n + 1) / (n * (n + 1))
    return abs((a * c) @ p + (b * c) @ t)**2, abs((a * c) @ t + (b * c) @ p)**2


def weights(dirs, share, polarised):
    """Sum a detector's catch into angle bins.

    dirs: unit vectors spread evenly over the whole sphere. share: how much of the light along each
    reaches the detector, [place][direction]. polarised: unit vector of the laser's electric field.
    Returns W1, W2 [place][angle], so that cross-section = sum(|S1|^2 W1 + |S2|^2 W2) / k^2.
    """
    share = np.atleast_2d(share)
    p = np.asarray(polarised, float)
    q = np.cross([1.0, 0, 0], p)
    a, b = dirs @ p, dirs @ q
    c2 = a**2 / np.maximum(a**2 + b**2, 1e-15)         # cosine squared of the angle round the laser from the field
    k = np.clip(np.digitize(np.arccos(np.clip(dirs[:, 0], -1, 1)), EDGES) - 1, 0, len(THETA) - 1)
    ring = 2 * math.pi * (np.cos(EDGES[:-1]) - np.cos(EDGES[1:]))         # solid angle of each angle bin
    each = np.bincount(k, minlength=len(THETA)).astype(float)
    f = ring / np.maximum(each, 1)
    out = [np.array([np.bincount(k, s * w, len(THETA)) * f for s in share]) for w in (1 - c2, c2)]
    return out[0], out[1]


def cross_section(d_um, m, nm, w1, w2):
    """Light sent to the detector for 1 W/um2 on the particle: um2, [index][place]."""
    s1, s2 = intensities(d_um, m, nm)
    k = 2 * math.pi / (nm * 1e-3)
    return (s1 @ w1.T + s2 @ w2.T) / k**2


def sphere(n):
    """n directions spread evenly over a sphere."""
    i = np.arange(n) + 0.5
    x, a = 1 - 2 * i / n, math.pi * (1 + math.sqrt(5)) * i
    s = np.sqrt(1 - x * x)
    # the spiral's axis is tilted off the laser, so that rings of angle are filled evenly
    v = np.column_stack([x, s * np.cos(a), s * np.sin(a)])
    c, z = math.cos(1.0), math.sin(1.0)
    return v @ np.array([[c, z, 0], [-z, c, 0], [0, 0, 1.0]])


def check():
    """[(what, ours, known)]"""
    rows = []
    # Bohren and Huffman 1983, appendix A: 0.525 um radius, index 1.55, 632.8 nm
    a, b = coefficients(2 * math.pi * 0.525 / 0.6328, 1.55)
    x, n = 2 * math.pi * 0.525 / 0.6328, np.arange(1, a.shape[1] + 1)
    q = 2 / x**2 * ((2 * n + 1) * (abs(a)**2 + abs(b)**2)).sum()
    back = abs(((2 * n + 1) * (-1.0)**n * (a - b)).sum())**2 / x**2
    rows += [("Bohren and Huffman's example, all scattered light", q, 3.10543), ("the same, straight back", back, 2.92534)]
    # very small sphere: closed formula, whole sphere, through the same angle bins as the detectors
    d, m, nm = 0.02, 1.5, 658
    dirs = sphere(200000)
    w1, w2 = weights(dirs, np.ones(len(dirs)), (0, 0, 1))
    k = 2 * math.pi / (nm * 1e-3)
    known = 8 / 3 * math.pi * k**4 * (d / 2)**6 * ((m**2 - 1) / (m**2 + 2))**2
    rows.append(("0.02 um sphere against the small-particle formula, um2 x 1e9", 1e9 * cross_section(d, m, nm, w1, w2)[0, 0], 1e9 * known))
    # a 40 degree cone to the side, field along z, against another package
    import miepython as mie
    side = (dirs @ [0, 1.0, 0] > math.cos(math.radians(40))).astype(float)
    w1, w2 = weights(dirs, side, (0, 0, 1))
    for d, m, nm in ((0.1, 1.5, 405), (0.3, 1.58, 658), (1.0, 1.75 + 0.63j, 520), (3.0, 1.53 + 0.003j, 658), (10.0, 1.5, 405)):
        mu = np.cos(np.linspace(0, math.pi, 20001))
        pm = mie.phase_matrix(np.conj(complex(m)), math.pi * d / (nm * 1e-3), mu, norm="qsca")
        th = np.arccos(dirs[:, 0])
        c = (dirs[:, 2]**2 - dirs[:, 1]**2) / np.maximum(1 - dirs[:, 0]**2, 1e-12)
        g = np.linspace(0, math.pi, 20001)
        s = np.interp(th, g, pm[0, 0]) + np.interp(th, g, pm[0, 1]) * c
        rows.append((f"{d} um, index {m}, {nm} nm, 40 degree cone, against miepython, um2", cross_section(d, m, nm, w1, w2)[0, 0],
                     math.pi * d**2 / 4 * (s * side).mean() * 4 * math.pi))
    return rows


if __name__ == "__main__":
    for what, ours, known in check():
        print(f"{what:85s} {ours:.6g}  {known:.6g}  {100 * (ours / known - 1):+.2f}%")
