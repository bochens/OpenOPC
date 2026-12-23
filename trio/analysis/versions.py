"""Cheaper versions of Trio: what does each saving lose?

For each set of sensors: violet scatter over noise at 0.10 and 0.12 um, time stamp error, flight-time
size error, and how well optical size and refractive index are recovered from the brightness of all scatter signals.
Clear and absorbing spheres; dim end = 10th percentile over index 1.40 to 1.60. Calculation only.

    python versions.py [strong | cool | cooler]
"""
import numpy as np, sys
import scattering as sc
sc.CHANNELS["fwd"] = sc.CollectionChannel("fwd", *sc._ring(12, 18))      # the ring as designed
import trio as T
from common import write
from multiprocessing import Pool

Q, HC, KB = T.Q, T.HC, T.KB; SPEED = 80.
# laser sets: wavelengths (nm), power at the jet (W), sheet thickness (m). "strong" is the first choice; "cool" uses a 50 mW green
# diode and OpenOPC Light's 658 nm red diode, which allow a hotter case and give off much less heat
SETS = dict(strong=((520, 638, 405), (.063, .090, .120), (35e-6, 38e-6, 24e-6)), cool=((520, 658, 405), (.025, .045, .120), (35e-6, 39e-6, 24e-6)),
            cooler=((520, 658, 405), (.025, .045, .080), (35e-6, 39e-6, 24e-6)))
NAME = sys.argv[1] if len(sys.argv) > 1 else "strong"
NM, WATT, THICK = SETS[NAME]; WIDTH = .25e-3
SIG = np.array(THICK)/4/SPEED
W = (*sc.theta_weights(), *sc.angular_functions(130, np.cos(sc.THETA)))
# efficiency at 520, 638, 405 nm. Avalanche: S12053-10; plain: S1223 class silicon, 0.45 A/W at 660 nm
EFF = dict(apd=(.70, .80, .45), pin=(.70, .82, .40))
GAIN = {"fwd": (4, 20e3), "a45": (10, 40e3), "a90": (30, 100e3), "a135": (30, 100e3), "tilt": (30, 100e3), "wide": (30, 100e3)}
AMP_PIN = .35e-12      # A per root Hz, 200 kohm and a low noise amplifier


def channel(name, kind, filt=False, stray=10e-9, loss=.85):
    """noise (electrons^2/s), collected fraction per colour, excess noise factor"""
    eff = np.array(EFF[kind]); g, ohm = GAIN[name] if kind == "apd" else (1, 0); F = g**.3
    see = np.array([0, 0, .8]) if filt else np.array([loss]*3)*1
    if name == "wide" and not filt: see = np.array([.7, .7, .85])      # the lens is set for violet, so some green and red misses the pinhole
    rate = sum(stray*(see[j] > 0)*NM[j]*1e-9/HC*eff[j] for j in range(3))
    amp = np.hypot(np.sqrt(4*KB*300/ohm), .3e-12)/g if kind == "apd" else AMP_PIN
    return F*rate + .5*(amp/Q)**2 + .5e-13*rate**2, see*eff, F


FLU = np.array([2*w/(np.pi*WIDTH/2)*np.sqrt(np.pi/2)/SPEED/(HC/(nm*1e-9)) for w, nm in zip(WATT, NM)])   # photons per m2 per crossing


def cross(a):
    d, nm, ms = a; return sc.collected(d, ms, nm, *W)*1e-12


pin = lambda *a: dict.fromkeys(a, "pin")
VERS = {
 "A as drawn: 6 avalanche": dict(fwd="apd", a45="apd", a90="apd", a135="apd", tilt="apd", wide="apdF"),
 "A2 no violet filter": dict(fwd="apd", a45="apd", a90="apd", a135="apd", tilt="apd", wide="apd"),
 "B avalanche ring 45 violet, plain 90 135 tilted": dict(fwd="apd", a45="apd", wide="apdF", **pin("a90", "a135", "tilt")),
 "C avalanche violet, plain ring 45 90 135 tilted": dict(wide="apdF", **pin("fwd", "a45", "a90", "a135", "tilt")),
 "D avalanche violet, plain ring 45 135 tilted": dict(wide="apdF", **pin("fwd", "a45", "a135", "tilt")),
 "E avalanche violet, plain ring 45 90 135": dict(wide="apdF", **pin("fwd", "a45", "a90", "a135")),
 "F avalanche violet, plain ring 45 135": dict(wide="apdF", **pin("fwd", "a45", "a135")),
 "G avalanche violet, plain ring 45 90": dict(wide="apdF", **pin("fwd", "a45", "a90")),
 "H avalanche violet, plain ring 45": dict(wide="apdF", **pin("fwd", "a45")),
 "I avalanche violet, plain 45": dict(wide="apdF", **pin("a45")),
}
CLEAR = np.arange(1.40, 1.601, .02) + 1e-5j
TS = (.1, .12, .15, .3, .5, .7, 1., 2., 5.)

if __name__ == "__main__":
    pool = Pool(4); names = sc.NAMES
    tab = {(d, nm): c for (d, nm), c in zip([(d, nm) for d in TS for nm in NM], pool.map(cross, [(d, nm, CLEAR) for d in TS for nm in NM]))}
    D = np.exp(np.linspace(np.log(.2), np.log(6.), 170)); n = np.arange(1.33, 1.621, .015); K = (1e-4, 3e-3, .03, .2); ms = np.array([a + 1j*b for a in n for b in K])
    big = np.array(pool.map(cross, [(d, nm, ms) for d in D for nm in NM], chunksize=8)).reshape(len(D), 3, len(ms), -1)   # size, colour, index, channel
    rng = np.random.default_rng(1); rows = []; counts = []
    # test particles between the grid points
    M = 3000; td = np.exp(rng.uniform(np.log(.3), np.log(5.), M)); tn = rng.uniform(1.36, 1.59, M); tk = 10**rng.uniform(-4, -1, M)
    test = np.array(pool.map(cross, [(d, nm, np.array([a + 1j*b])) for d, a, b in zip(td, tn, tk) for nm in NM], chunksize=8)).reshape(M, 3, -1)
    for stray in (10e-9, 50e-9):
        for v, det in VERS.items():
            ch = {c: channel(c, k[:3], k.endswith("F"), stray) for c, k in det.items()}; snr = {}; ns = {}
            for d in TS:
                info = np.zeros(3); best = 0
                for c, (b, see, F) in ch.items():
                    e = np.array([np.percentile(tab[d, nm][:, names.index(c)], 10) for nm in NM])*FLU*see
                    if stray == 10e-9 and v[0] in "AC" and v[1] == " ": counts.append([v[:1], c, d, *map(float, (e/F**0).round(1)), float(b)])
                    for j in range(3):
                        s = SIG[j]; t = np.linspace(-5, 5, 401)*s; g = np.exp(-.5*(t/s)**2)/s/np.sqrt(2*np.pi)
                        info[j] += ((e[j]*g*t/s**2)**2/(F*e[j]*g + b)).sum()*(t[1] - t[0])
                        if j == 2: best = max(best, e[j]/np.sqrt(b*2*np.sqrt(np.pi)*s))
                snr[d] = best; ns[d] = np.hypot(1e9/np.sqrt(np.maximum(info, 1e-9)), .2)
            st = [[ns[d][j] for j in range(3)] for d in T.SIZES]
            aps = T.size_error([.15e-3, .35e-3, .55e-3], SPEED, st, .003, wrong_gap=.001)
            # optical size and index from all brightnesses
            sig, mod, var = [], [], []
            for c, (b, see, F) in ch.items():
                i = names.index(c)
                for j in range(3):
                    if see[j] == 0: continue
                    e = test[:, j, i]*FLU[j]*see[j]; s0 = np.sqrt(b*2*np.sqrt(np.pi)*SIG[j])
                    r2 = .05**2 + .08**2 + (s0/e)**2 + F/e; sig.append(np.log(e) + rng.normal(0, 1, M)*np.sqrt(np.minimum(r2, 1))); var.append(np.minimum(r2, 4.))
                    mod.append(np.log(big[:, j, :, i]*FLU[j]*see[j]))
            sig, var, mod = np.array(sig), np.array(var), np.array(mod); ed, en, ek = [], [], []
            for q in range(M):
                x = (((mod - sig[:, q, None, None])**2)/var[:, q, None, None]).sum(0)/2; p = np.exp(-(x - x.min())); p /= p.sum()
                m = p.sum(0); ld = (p.sum(1)*np.log(D)).sum(); ed.append(abs(ld - np.log(td[q]))); en.append(abs((m*ms.real).sum() - tn[q])); ek.append(abs((m*np.log10(ms.imag)).sum() - np.log10(tk[q])))
            ed, en, ek = map(np.array, (ed, en, ek))
            rows.append([v, stray*1e9, *[float(round(snr[d], 1)) for d in (.1, .12, .15)], *[float(round(float(np.mean(ns[d][:2])), 2)) for d in (.3, .5, 1.)], *[float(round(x, 1)) for x in aps[:4]],
                         *[round(float(100*np.percentile(ed[s], 68)), 1) for s in (td < .7, td >= .7)], round(100*float(np.mean(ed > .10)), 1), round(float(np.percentile(en, 68)), 3), round(float(np.percentile(ek, 68)), 2)])
            print(*rows[-1], sep=" | ", flush=True)
    write("versions" if NAME == "strong" else "versions_" + NAME, ["version", "stray_nW", "violet_0.10", "violet_0.12", "violet_0.15", "green_red_ns_0.3", "ns_0.5", "ns_1", "aps_pct_0.3", "aps_0.5", "aps_0.7", "aps_1", "optical_size_68pct_pct_below_0.7", "above_0.7", "share_over_10pct_wrong", "index_68pct", "log10k_68pct"], rows)
    write("trio_electrons" if NAME == "strong" else "trio_electrons_" + NAME, ["version", "detector", "d_um", "electrons_green", "electrons_red", "electrons_violet", "noise_e2_per_s"], counts)
