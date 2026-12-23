"""How well can one particle's size and refractive index be worked out?

For each detector layout: make particles, add the errors a real instrument
has, then find every particle that could have given those signals (sequential
Monte Carlo, a sampled version of Bayes' rule). The spread of the answers is
the uncertainty. Particles here are spheres; see shapes.py for the rest.

Unknowns per particle: diameter D, real index n at 638 nm, absorption k at
638 nm, how much larger n is at 405 nm, and how k changes with colour. The
last two only matter when more than one wavelength is used: a new colour
brings new unknowns as well as new data.
"""
import os, sys, time
import numpy as np
import numba as nb
import scattering as sc

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = "/tmp/openopc_table2.npz"
LD = np.linspace(np.log(0.1), np.log(8.0), 561)
N = np.arange(1.28, 1.861, 0.01)
LK = np.linspace(np.log(1e-4), np.log(1.5), 15)
NCH = len(sc.NAMES); NW = len(sc.WAVELENGTHS)

# --- instrument assumptions ---
POWER_W = np.array([0.10, 0.15, 0.20])       # at the jet: 405, 638, 850 nm
AREA_M2 = 1.0e-3*40e-6                        # light sheet 1 mm x 40 um
TRANSIT_S = 40e-6/3.5                         # 1 cm3/s through a 0.6 mm jet
EFFICIENCY = np.array([0.25, 0.12, 0.05])    # optics x silicon photomultiplier
EXCESS = 1.3                                  # photomultiplier gain noise
BACKGROUND = 3e-4                             # air + stray light, um2 per sr


def solid_angles():
    out = []
    for ch in sc.CHANNELS.values():
        w = sc.channel_azimuth_weights(sc.THETA, sc.BEAM, ch)[0]
        out.append(np.trapezoid(w*np.sin(sc.THETA), sc.THETA))
    return np.array(out)


def electrons_per_um2():
    wl = np.array(sc.WAVELENGTHS)*1e-9
    photon = 6.626e-34*2.998e8/wl
    return POWER_W/AREA_M2*1e-12*TRANSIT_S/photon*EFFICIENCY


def build_table():
    if os.path.exists(TABLE):
        return np.load(TABLE)["t"]
    from multiprocessing import Pool
    with Pool(4) as p:
        t = np.array(p.map(_row, range(LD.size), chunksize=4))
    t = np.log(np.maximum(t, 1e-14)).astype(np.float32)
    np.savez(TABLE, t=t)
    return t


_w = None
def _row(i):
    global _w
    os.environ["OPENBLAS_NUM_THREADS"] = "1"
    if _w is None:
        _w = (*sc.theta_weights(), *sc.angular_functions(140, np.cos(sc.THETA)))
    m = (N[:, None] + 1j*np.exp(LK)[None]).ravel()
    return np.stack([sc.collected(np.exp(LD[i]), m, wl, *_w)
                     .reshape(N.size, LK.size, NCH) for wl in sc.WAVELENGTHS], 2)


@nb.njit(fastmath=True)
def signals(t, p, use, out):
    """log cross-section in each used channel; p = lnD, n, lnk, dn, b."""
    last = -1
    fd = (p[0]-LD0)/LDs
    i = min(max(int(fd), 0), t.shape[0]-2); fd -= i
    for c in range(use.size):
        w = use[c]//NCH_; ch = use[c] % NCH_
        if w != last:
            last = w
            n = p[1] + (p[3] if w == 0 else (0. if w == 1 else -0.3*p[3]))
            lk = p[2] + p[4]*LOGW[w]
            fn = (n-N0)/Ns; j = min(max(int(fn), 0), t.shape[1]-2); fn = min(max(fn-j, 0.), 1.)
            fk = (lk-LK0)/LKs; l = min(max(int(fk), 0), t.shape[2]-2); fk = min(max(fk-l, 0.), 1.)
        s = 0.
        for a in range(2):
            ga = fd if a else 1-fd
            for b in range(2):
                gb = fn if b else 1-fn
                s += ga*gb*((1-fk)*t[i+a, j+b, l, w, ch] + fk*t[i+a, j+b, l+1, w, ch])
        out[c] = s


LD0, LDs, N0, Ns, LK0, LKs = LD[0], LD[1]-LD[0], N[0], N[1]-N[0], LK[0], LK[1]-LK[0]
NCH_ = NCH
LOGW = np.log(638/np.array(sc.WAVELENGTHS))
LO = np.array([np.log(0.11), 1.33, np.log(1e-4), 0.0, -0.5])
HI = np.array([np.log(7.5), 1.80, np.log(1.0), 0.04, 4.0])


@nb.njit(fastmath=True)
def misfit(t, p, use, y, e, s0, Li, tmp, r):
    signals(t, p, use, tmp)
    q = 0.
    for c in range(use.size):
        r[c] = np.log(e[c]*np.exp(tmp[c]) + s0[c]) - y[c]
        z = 0.
        for d in range(c+1):
            z += Li[c, d]*r[d]
        q += z*z
    return q


@nb.njit(fastmath=True)
def smc_one(t, use, y, E, S0, li, seed, N0p=16000, Np=1200, moves=6):
        dim = 5
        stats = np.zeros(11); draws = np.zeros((200, dim))
        np.random.seed(seed)
        tmp = np.zeros(use.size); r = np.zeros(use.size)
        P = np.zeros((N0p, dim)); X = np.zeros(N0p)
        for i in range(N0p):
            for d in range(dim):
                P[i, d] = LO[d] + (HI[d]-LO[d])*np.random.random()
            X[i] = misfit(t, P[i], use, y, E, S0, li, tmp, r)
        beta = 0.; first = True
        while beta < 1.:
            target = Np if first else X.size*0.5
            lo, hi = 0., 1.-beta
            xm = X.min()
            for _ in range(40):
                g = hi if _ == 0 else 0.5*(lo+hi)
                w = np.exp(-0.5*g*(X-xm))
                ess = w.sum()**2/(w*w).sum()
                if _ == 0:
                    if ess >= target: break
                    continue
                if ess > target: lo = g
                else: hi = g
            beta = min(1., beta+g); 
            if beta > 1-1e-9: beta = 1.
            cw = np.cumsum(w); cw /= cw[-1]
            u0 = np.random.random()/Np
            Q = np.zeros((Np, dim)); XQ = np.zeros(Np); i = 0
            for a in range(Np):
                while i < cw.size-1 and cw[i] < u0 + a/Np: i += 1
                Q[a] = P[i]; XQ[a] = X[i]
            P = Q; X = XQ; first = False
            for mv in range(moves):
                # differential-evolution moves follow the shape of the cloud
                g0 = 1.0 if mv == 3 else 0.7*np.random.random()
                for a in range(Np):
                    b1 = np.random.randint(Np); b2 = np.random.randint(Np)
                    new = P[a].copy(); ok = True
                    for d in range(dim):
                        new[d] += g0*(P[b1, d]-P[b2, d]) + 0.002*(HI[d]-LO[d])*np.random.randn()*(0.1 if d == 0 else 1.)
                        if new[d] < LO[d] or new[d] > HI[d]: ok = False
                    if ok:
                        xn = misfit(t, new, use, y, E, S0, li, tmp, r)
                        if np.log(np.random.random()) < -0.5*beta*(xn-X[a]):
                            P[a] = new; X[a] = xn
        for d in range(3):
            stats[d] = P[:, d].mean(); stats[3+d] = P[:, d].std()
        stats[6] = X.min()
        stats[7] = np.mean(P[:, 2] > np.log(0.03))
        stats[8] = np.quantile(P[:, 0], 0.05); stats[9] = np.quantile(P[:, 0], 0.95)
        stats[10] = np.mean(P[:, 2])
        for a in range(200): draws[a] = P[a*(Np//200)]
        return stats, draws


@nb.njit(parallel=True)
def smc(t, use, Y, E, S0, LI, seed):
    M = Y.shape[0]
    stats = np.zeros((M, 11)); draws = np.zeros((M, 200, 5))
    for q in nb.prange(M):
        a, b = smc_one(t, use, Y[q], E, S0, LI[q], seed + q)
        stats[q] = a; draws[q] = b
    return stats, draws


def covariance(use, frac, cal, beam, common):
    w = use//NCH
    same = (w[:, None] == w[None]).astype(float)
    c = common**2 + beam**2*same
    return c[None] + np.array([np.diag(cal**2 + f**2) for f in frac])


OMEGA = solid_angles()


def prepare(use):
    e = electrons_per_um2()[use//NCH]
    bg = e*BACKGROUND*OMEGA[use % NCH]
    s0 = np.sqrt(EXCESS*bg + 25.)
    return e, bg, s0


def observe(logc, use, rng, cal, beam, common, cal_fixed=None, beam_fixed=None):
    """Turn true log cross-sections into measured y = ln(signal + s0)."""
    e, bg, s0 = prepare(use)
    M = logc.shape[0]; w = use//NCH
    g = rng.normal(0, common, (M, 1)) + rng.normal(0, 1, (M, NW))[:, w]*beam
    g = g + (rng.normal(0, 1, (M, use.size))*cal if cal_fixed is None else cal_fixed)
    if beam_fixed is not None: g = g + beam_fixed
    s = e*np.exp(logc + g)
    s = s + rng.normal(0, 1, s.shape)*np.sqrt(EXCESS*(s+bg) + 25.)
    s = np.maximum(s, -0.5*s0)
    y = np.log(s + s0)
    frac = np.sqrt(EXCESS*(np.maximum(s, 0)+bg) + 25.)/(np.maximum(s, 0)+s0)
    return y, frac


def retrieve(t, logc, use, rng, cal=.03, beam=.03, common=.03, assumed=None, seed=1, **kw):
    y, frac = observe(logc, use, rng, cal, beam, common, **kw)
    a = assumed or (cal, beam, common)
    cov = covariance(use, frac, *a)
    li = np.array([np.linalg.inv(np.linalg.cholesky(c)) for c in cov])
    e, _, s0 = prepare(use)
    return smc(t, use, y, e, s0, li, seed)


def true_signals(t, P, use):
    out = np.zeros((len(P), use.size))
    for i, p in enumerate(P): signals(t, p, use, out[i])
    return out


def layout(wls, chans):
    return np.array([sc.WAVELENGTHS.index(w)*NCH + sc.NAMES.index(c) for w in wls for c in chans])


FOUR = ("fwd", "a45", "a90", "a135")
EIGHT = ("fwd", "a45", "a70", "a90", "a110", "a135", "back", "tilt")
SIX = FOUR + ("a90", "tilt")      # the second a90 is the mirror-image detector
LAYOUTS = {
    "1 colour, 1 wide (638, version 1)": layout([638], ["wide"]),
    "1 colour, 1 wide (405)": layout([405], ["wide"]),
    "2 colours, 1 wide": layout([405, 638], ["wide"]),
    "3 colours, 1 wide": layout([405, 638, 850], ["wide"]),
    "1 colour, 2 angles": layout([405], ["fwd", "back"]),
    "2 colours, 2 angles": layout([405, 638], ["fwd", "back"]),
    "1 colour, 4 angles": layout([405], FOUR),
    "1 colour, 4 angles + tilt": layout([405], FOUR + ("tilt",)),
    "1 colour, 8 angles": layout([405], EIGHT),
    "2 colours, 4 angles": layout([405, 850], FOUR),
    "3 colours, 4 angles": layout([405, 638, 850], FOUR),
    "2 colours, 6 detectors (chosen)": layout([405, 638], SIX),
    "3 colours, 8 angles": layout([405, 638, 850], EIGHT),
}
SIZES = (0.2, 0.3, 0.5, 0.8, 1.2, 2.0, 4.0)


def sc_smooth(x, y):
    """Rising curve closest to y, as in sizedistmerge's monotone response."""
    from sklearn.isotonic import IsotonicRegression
    return IsotonicRegression().fit_transform(x, y) + 1e-7*np.arange(len(x))


def population(rng, d, m, absorbing=None):
    P = LO + (HI-LO)*rng.random((m, 5))
    P[:, 0] = np.log(d) + rng.uniform(-.1, .1, m)
    if absorbing is False: P[:, 2] = rng.uniform(np.log(1e-4), np.log(3e-3), m)
    if absorbing is True: P[:, 2] = rng.uniform(np.log(.1), np.log(.8), m)
    return P


def summary(P, st):
    """Median absolute errors: size %, n; and absorbing/clear mistakes %."""
    ed = 100*np.median(abs(np.expm1(st[:, 0]-P[:, 0])))
    clear = P[:, 2] < np.log(.01); dark = P[:, 2] > np.log(.1)
    en = np.median(abs(st[clear, 1]-P[clear, 1]))
    bad = np.r_[st[clear, 7] > .5, st[dark, 7] < .5].mean()*100
    cover = np.mean((P[:, 0] > st[:, 8]) & (P[:, 0] < st[:, 9]))*100
    return ed, en, bad, cover


if __name__ == "__main__":
    t0 = time.time(); t = build_table(); print(f"table {time.time()-t0:.0f} s", flush=True)
    print("electrons per um2:", electrons_per_um2(), "solid angles:", dict(zip(sc.NAMES, OMEGA.round(3))))
    M = int(sys.argv[1]) if len(sys.argv) > 1 else 120
    for name, use in LAYOUTS.items():
        t1 = time.time(); row = []
        for d in SIZES:
            rng = np.random.default_rng(int(d*1000)); P = population(rng, d, M)
            st, _ = retrieve(t, true_signals(t, P, use), use, rng)
            row.append(summary(P, st))
        row = np.array(row)
        print(f"{name:36s}", "D% " + " ".join(f"{v:5.1f}" for v in row[:, 0]),
              "| n " + " ".join(f"{v:.3f}" for v in row[:, 1]),
              "| wrong% " + " ".join(f"{v:3.0f}" for v in row[:, 2]),
              f"| cover {row[:, 3].mean():.0f}  {time.time()-t1:.0f}s", flush=True)
