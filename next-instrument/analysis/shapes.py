"""Scattering by particles that are not plain spheres.

The particle is cut into small cubes that each act as a tiny antenna
(discrete dipole approximation). This handles irregular grains, coatings
and soot-like clumps. The table of signals has the same channels as
scattering.py plus mirror-image detectors on the other side of the beam.
For a sphere the two sides must be equal, so their ratio shows shape.
"""
import sys
import numpy as np
from scipy.fft import fftn, ifftn, next_fast_len
from scipy.sparse.linalg import LinearOperator, bicgstab
import scattering as sc

PAIRS = ("a45", "a90", "a135")
RNG = np.random.default_rng(0)


def _points(cone, count):
    i = np.arange(count) + .5
    ang = np.arccos(1 - i/count*(1 - np.cos(np.deg2rad(cone.half_angle_deg))))
    return cone.directions(ang, np.pi*(1 + 5**.5)*i)


def detectors():
    """name -> (directions, solid angle per direction)"""
    out = {}
    for name, ch in sc.CHANNELS.items():
        cone = ch.collect[0]
        pts = _points(cone, {"wide": 500, "fwd": 400, "back": 400}.get(name, 70))
        keep = ch.accepts(pts)
        out[name] = pts[keep], cone.solid_angle_sr/len(pts)
    for name in PAIRS:
        pts, w = out[name]
        out[name + "_m"] = pts*np.array([1, -1, 1]), w
    return out


DET = detectors()
KEYS = list(DET)
DIRS = np.concatenate([DET[k][0] for k in KEYS])
SPLIT = np.cumsum([len(DET[k][0]) for k in KEYS])[:-1]


def solve(index, spacing_um, wavelength_um):
    """index: 3-D complex array, 0 where empty. Returns C per detector, um2."""
    k = 2*np.pi/wavelength_um; d = spacing_um
    pos = np.argwhere(index != 0); m = index[index != 0]
    eps = m**2
    cm = 3*d**3/(4*np.pi)*(eps - 1)/(eps + 2)
    # lattice dispersion relation (Draine and Flatau), S for light along z, E along x: 0
    corr = (-1.8915316 + 0.1648469*eps)*(k*d)**2 - 2j/3*(k*d)**3
    alpha = cm/(1 + cm/d**3*corr)
    shape = [next_fast_len(2*n) for n in index.shape]
    ax = [np.where(np.arange(s) <= s//2, np.arange(s), np.arange(s) - s)*d for s in shape]
    r = np.stack(np.meshgrid(*ax, indexing="ij"))
    R = np.sqrt((r**2).sum(0)); R[0, 0, 0] = 1
    g = np.exp(1j*k*R)/R**3
    A = {}
    for i in range(3):
        for j in range(i, 3):
            rr = r[i]*r[j]
            v = g*(k**2*(rr - (i == j)*R**2) + (1 - 1j*k*R)/R**2*((i == j)*R**2 - 3*rr))
            v[0, 0, 0] = 0
            A[i, j] = A[j, i] = fftn(v).astype(np.complex64)
    ix = tuple(pos.T); size = len(pos)

    def matvec(p):
        p = p.reshape(3, size); f = []
        for c in range(3):
            box = np.zeros(shape, np.complex64); box[ix] = p[c]; f.append(fftn(box))
        return np.concatenate([p[i]/alpha + ifftn(sum(A[i, j]*f[j] for j in range(3)))[ix] for i in range(3)])

    xyz = (pos - pos.mean(0))*d
    inc = np.zeros((3, size), complex); inc[0] = np.exp(1j*k*xyz[:, 2])
    pol, info = bicgstab(LinearOperator((3*size,)*2, matvec, dtype=complex), inc.ravel(),
                         x0=(inc*alpha).ravel(), rtol=1e-3, maxiter=600)
    if info: raise RuntimeError("no convergence")
    pol = pol.reshape(3, size)
    F = np.array([np.exp(-1j*k*(xyz @ u)) @ pol.T for u in DIRS])
    F -= DIRS*(F*DIRS).sum(1)[:, None]
    I = k**4*(abs(F)**2).sum(1)
    return np.array([p.sum()*DET[n][1] for p, n in zip(np.split(I, SPLIT), KEYS)])


def grid(half, n):
    a = (np.arange(n) - (n-1)/2)*2*half/n
    return np.stack(np.meshgrid(a, a, a, indexing="ij")), 2*half/n


def rotation(rng):
    q, r = np.linalg.qr(rng.normal(size=(3, 3))); q = q*np.sign(np.diag(r))
    return q if np.linalg.det(q) > 0 else -q


def grain(d_um, rng, step):
    """Convex irregular grain: a stretched ball cut by random flat faces."""
    half = d_um*1.15; xyz, h = grid(half, int(np.ceil(2*half/step)))
    p = np.tensordot(rotation(rng), xyz, 1)/np.array([1.25, 1.0, .75])[:, None, None, None]
    faces = rng.normal(size=(14, 3)); faces /= np.linalg.norm(faces, axis=1)[:, None]
    dist = rng.uniform(.75, 1.1, 14)
    val = np.max([np.tensordot(f, p, 1)/q for f, q in zip(faces, dist)], 0)
    val = np.maximum(val, np.sqrt((p**2).sum(0))/1.12)   # no long spikes
    # choose the cut so that the volume equals a ball of diameter d_um
    count = int(round(np.pi/6*d_um**3/h**3))
    return val <= np.partition(val.ravel(), count)[count], h


def coated(d_um, core_um, step, m_core, m_shell, offset=0.):
    xyz, h = grid(d_um/2*1.02, int(np.ceil(1.02*d_um/step)))
    out = np.where((xyz**2).sum(0) <= (d_um/2)**2, m_shell, 0).astype(complex)
    s = xyz.copy(); s[0] -= offset
    out[(s**2).sum(0) <= (core_um/2)**2] = m_core
    return out, h


def soot(d_um, rng, step, m, primary=0.045):
    """Clump of touching balls, 45 nm each, solid volume of a ball d_um."""
    count = int(round((d_um/primary)**3)); c = [np.zeros(3)]
    while len(c) < count:           # stick new balls on, keeping it open
        base = c[rng.integers(len(c))]; u = rng.normal(size=3); u /= np.linalg.norm(u)
        new = base + u*primary*.98
        dist = np.linalg.norm(np.array(c) - new, axis=1)
        if dist.min() > .97*primary*.98 and (dist < 1.3*primary).sum() <= 2: c.append(new)
    c = np.array(c) @ rotation(rng); c -= (c.max(0) + c.min(0))/2
    half = abs(c).max() + primary; xyz, h = grid(half, int(np.ceil(2*half/step)))
    mask = np.zeros(xyz.shape[1:], bool)
    for q in c: mask |= ((xyz - q[:, None, None, None])**2).sum(0) <= (primary/2)**2
    return mask*m, h


def step_for(d, wl, m):
    return min(wl/1000/(2*np.pi)/abs(m)*0.75, d/18)


def job(a):
    """One particle at all three colours. d is the solid-volume diameter, um."""
    kind, d, i = a; rng = np.random.default_rng([len(kind), int(d*1000), i]); out = []
    state = rng.bit_generator.state
    for wl in sc.WAVELENGTHS:
        rng.bit_generator.state = state      # same particle at each colour
        if kind == "dust":
            m = {405: 1.56 + .006j, 638: 1.54 + .0015j, 850: 1.53 + .001j}[wl]
            s, h = grain(d, rng, step_for(d, wl, m)); idx = s*m
        elif kind == "salt_cube":
            m = 1.55 + 0j; L = d*(np.pi/6)**(1/3)
            xyz, h = grid(L*.9, int(np.ceil(1.8*L/step_for(d, wl, m))))
            idx = (abs(np.tensordot(rotation(rng), xyz, 1)).max(0) <= L/2)*m
        elif kind == "coated_soot":
            idx, h = coated(d, d*.5, step_for(d, wl, 1.75), 1.95 + .79j, 1.48 + 0j,
                            offset=.12*d*(i % 2))
        elif kind == "soot":
            idx, h = soot(d, rng, .0125, 1.95 + .79j)
        elif kind == "sphere":
            m = 1.55 + .01j; xyz, h = grid(d/2*1.02, int(np.ceil(1.02*d/step_for(d, wl, m))))
            idx = ((xyz**2).sum(0) <= (d/2)**2)*m
        idx = idx[tuple(slice(a.min(), a.max() + 1) for a in np.nonzero(idx))]
        solid = d if kind != "soot" else 0
        if solid:                            # exact volume despite the cubes
            h = (np.pi/6*solid**3/np.count_nonzero(idx))**(1/3)
        out.append(solve(idx, h, wl/1000))
    return a, np.array(out)


if __name__ == "__main__":
    from multiprocessing import Pool
    if sys.argv[1:] == ["check"]:
        w = (*sc.theta_weights(), *sc.angular_functions(80, np.cos(sc.THETA)))
        for d in (.4, .8, 1.0):
            _, c = job(("sphere", d, 0))
            for wl, row in zip(sc.WAVELENGTHS, c):
                ref = sc.collected(d, 1.55 + .01j, wl, *w)[0]
                print(d, wl, "DDA/Mie", np.round(row[:9]/ref, 2), "mirror", np.round(row[9:]/row[[2, 4, 6]], 2))
        sys.exit()
    jobs = ([("dust", d, i) for d in (.4, .7, 1.0) for i in range(12)]
            + [("sphere", d, 0) for d in (.4, .7, 1.0)]
            + [("salt_cube", d, i) for d in (.4, .7) for i in range(10)]
            + [("coated_soot", d, i) for d in (.3, .4, .6, .8) for i in (0, 1)]
            + [("soot", d, i) for d in (.15, .25) for i in range(12)])
    jobs.sort(key=lambda j: -j[1])
    with Pool(4) as p: res = [(print(r[0], flush=True), r)[1] for r in p.imap_unordered(job, jobs)]
    np.savez("/tmp/openopc_shapes.npz", names=np.array([f"{a[0]}|{a[1]}|{a[2]}" for a, _ in res]),
             c=np.array([c for _, c in res]), keys=np.array(KEYS))
    print(len(res), "particles")
