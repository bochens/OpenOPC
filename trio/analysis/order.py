"""Which laser goes in the middle, and which scatter signals survive for small particles?

Scatter over steady noise in the best single sensor for each colour, for a clear
particle (index 1.45), 80 m/s, sheets 0.25 mm wide, 10 nW stray light of each colour
in every sensor. Then the size error for the possible orders.
"""
import numpy as np
import scattering as sc, trio as T
from common import write

W = (*sc.theta_weights(), *sc.angular_functions(60, np.cos(sc.THETA)))
SIZES = (.1, .12, .15, .2, .25, .3, .4, .5)
NARROW = ("ring", "a45", "a90l", "a135", "tilt")
LASER = {"green": (520, .063, 35e-6, .74), "red": (638, .090, 38e-6, .83), "violet": (405, .120, 24e-6, .45)}   # nm, W, sheet thickness, efficiency
GAIN = {"ring": (5, 20e3), "a45": (10, 40e3)}


def table(stray=10e-9, speed=80., width=.25e-3, wide_too=False):
    names = [n for n in sc.NAMES if any(n.startswith(k[:3]) for k in NARROW)]; out = {}
    rate = sum(stray*.8*nm*1e-9/T.HC*eff for nm, _, _, eff in LASER.values())
    for c, (nm, p, th, eff) in LASER.items():
        sig = th/4/speed; peak = 2*p/(np.pi*width/2*th/2)
        cs = np.array([sc.collected(d, np.array([1.45 + 1e-5j]), nm, *W)[0] for d in SIZES])*1e-12
        for n in names:
            g, r = GAIN.get(n, (30, 100e3)); F = g**.3
            b = F*rate + 2*T.KB*300/r/g**2/T.Q**2 + .5e-13*rate**2
            e = peak*cs[:, sc.NAMES.index(n)]*sig*np.sqrt(2*np.pi)*nm*1e-9/T.HC*.8*eff
            out[c, n] = e/np.sqrt(b*2*np.sqrt(np.pi)*sig)
    return out


if __name__ == "__main__":
    print("sensors known to the model:", sc.NAMES); rows = []
    for stray in (10e-9, 100e-9):
        t = table(stray); print(f"\nstray {stray*1e9:.0f} nW. sizes", SIZES)
        v = T.violet(80., thick=24e-6, stray=stray)[0]; v = np.interp(np.log(SIZES), np.log(T.SMALL), np.log(v)); print("violet, wide lens   ", np.exp(v).round(1))
        for c in LASER:
            best = np.max([x for (cc, n), x in t.items() if cc == c], 0); sums = np.sqrt(np.sum([x**2 for (cc, n), x in t.items() if cc == c], 0))
            print(f"{c:7s} best / all summed", " ".join(f"{a:.1f}/{b:.1f}" for a, b in zip(best, sums))); rows += [[stray*1e9, c, d, float(a), float(b)] for d, a, b in zip(SIZES, best, sums)]
    write("trio_small_flashes", ["stray_nW", "colour", "d_um", "best_sensor", "all_summed"], rows)
    rows = []; mm = 1e-3
    for name, z, o in (("green red violet", (.15, .35, .55), "grv"), ("violet red green", (.15, .35, .55), "vrg"), ("green violet red", (.15, .35, .55), "gvr"),
                       ("violet green red", (.15, .35, .55), "vgr"), ("green violet only", (.15, .55), "gv"), ("violet green only", (.15, .55), "vg")):
        for gap in (0., .001):
            e = T.size_error([x*mm for x in z], 80., T.stamps(80., o), .003, wrong_gap=gap); print(f"{name:20s} spacing error {100*gap:.1f} %: size error % at {T.SIZES}", e.round(1)); rows.append([name, 100*gap, *map(float, e)])
    write("trio_order", ["order", "spacing_error_pct", *[f"err_{d}um" for d in T.SIZES]], rows)
