"""Three light sheets on one fast air stream: smallest size, and what the third time stamp gives.

Part 1: violet scatter over steady noise for a wide lens or mirror around the violet crossing.
Part 2: aerodynamic size error from two and from three crossings. With two flight times, each
particle's own air speed can be solved for together with its size.
"""
import numpy as np, sys
import scattering as sc, air_paths as ap
from flight_time import MU, RHO_AIR, MFP
from common import write

Q, HC, KB = 1.602e-19, 6.626e-34*2.998e8, 1.38e-23
W = (*sc.theta_weights(), *sc.angular_functions(60, np.cos(sc.THETA)))
WIDE = sc.NAMES.index("wide")
SMALL = (.08, .1, .12, .15, .2, .3, .5)
CROSS = {d: sc.collected(d, np.array([1.45 + 1e-5j]), 405, *W)[0, WIDE]*1e-12 for d in SMALL}    # m2, clear particle at the dim end


def violet(speed, watts=.12, width=.25e-3, thick=30e-6, eff=.45, stray=10e-9, loss=.8, gain=10, ohm=40e3, seen=1e-3, collect=1.):
    """width, thick: full 1/e2 sizes of the sheet (m). collect: share of the 46 degree cone that is not blocked."""
    sig = thick/4/speed; peak = 2*watts/(np.pi*width/2*thick/2); photon = HC/405e-9; F = gain**.3
    air = 1.47e-5*(520/405)**4*seen*watts*2*np.pi*(1 - np.cos(np.deg2rad(46)))/4/np.pi
    rate = (stray + air)*loss/photon*eff; b = F*rate + 2*KB*300/ohm/gain**2/Q**2 + .5e-13*rate**2
    e = np.array([peak*CROSS[d]*collect*sig*np.sqrt(2*np.pi)/photon*loss*eff for d in SMALL])
    # the scatter signal adds its own noise to the timing, not to the decision whether anything is there
    return e/np.sqrt(b*2*np.sqrt(np.pi)*sig), e, sig


SIZES = (.3, .5, .7, 1., 2., 5.)


def fly(sizes, speed, goals, flow, cone=30., sample=.19, rho=1000., n=15, step=.02):
    """Arrival times (s) at each sheet, [size, path, sheet]. Same flow model as air_paths.fly."""
    out = [ap.fly(sizes, speed=speed, flow=flow, cone=cone, sample=sample, first=goals[0], gap=g - goals[0], rho=rho, n=n, step=step) for g in goals[1:]]
    return np.stack([np.zeros_like(out[0]), *out], -1)


def size_error(goals, speed, stamp_ns, unsteady, hole=.2e-3, wrong_gap=0.):
    """Size error (%) from sheets at goals (m), for each size. stamp_ns[size][sheet]: error of each time stamp."""
    flow = np.pi/4*hole**2*speed; base = fly(SIZES, speed, goals, flow)
    up = fly([1.03*d for d in SIZES], speed, goals, flow); fast = fly(SIZES, 1.01*speed, goals, 1.01*flow)
    m = len(goals) - 1; diff = np.diff(np.eye(m + 1), axis=0); out = []
    for i in range(len(SIZES)):
        L = lambda x: np.log(np.diff(x[i], axis=-1)); t = np.diff(base[i], axis=-1).mean(0)
        s = (L(up) - L(base)).mean(0)/np.log(1.03); v = (L(fast) - L(base)).mean(0)/np.log(1.01)
        cov = np.atleast_2d(np.cov(L(base).T)) + diff@np.diag((np.array(stamp_ns[i])*1e-9)**2)@diff.T/np.outer(t, t) + wrong_gap**2*np.eye(m)
        A = np.stack([s, v], 1); info = A.T@np.linalg.inv(cov)@A + np.diag([0, 1/max(unsteady, 1e-9)**2])
        out.append(100*np.sqrt(np.linalg.inv(info)[0, 0]))
    return np.array(out)


# time stamp error (ns) of the green and red scatter signal at 80 m/s, all sensors together, 10 nW stray light (small_particles.py)
GR = dict(zip(SIZES, (3.5, .54, .22, .26, .2, .2)))


def stamps(speed, order):
    snr, e, sig = violet(speed); v = dict(zip(SMALL, 1e9*sig*np.sqrt(2/snr**2 + 1.1*2/e)))
    get = lambda c, d: max(.2, v.get(d, .2)) if c == "v" else GR[d]*np.sqrt(80/speed)
    return [[get(c, d) for c in order] for d in SIZES]


if __name__ == "__main__":
    print("Violet scatter over noise at", SMALL, "um")
    rows = []
    for speed in (30, 40, 50, 60, 80, 100):
        for w, th in ((.4e-3, 40e-6), (.25e-3, 30e-6)):
            for eff, stray in ((.6, 10e-9), (.45, 10e-9), (.45, 30e-9), (.45, 100e-9)):
                r = violet(speed, width=w, thick=th, eff=eff, stray=stray)[0]; rows.append([speed, w*1e3, th*1e6, eff, stray*1e9, *map(float, r)])
                if speed in (40, 60, 80): print(f"{speed:4d} m/s, sheet {w*1e3:.2f} x {th*1e6:.0f} um, efficiency {eff}, stray {stray*1e9:.0f} nW:", r.round(1))
    write("trio_violet", ["m_per_s", "width_mm", "thick_um", "efficiency", "stray_nW", *[f"snr_{d}um" for d in SMALL]], rows)
    rows = []; mm = 1e-3
    layouts = {"two sheets .15 .35 (gr)": ((.15, .35), "gr"), "two far .15 .75 (gr)": ((.15, .75), "gr"), "three .15 .35 .55 (grv)": ((.15, .35, .55), "grv"),
               "three .15 .35 .75 (grv)": ((.15, .35, .75), "grv"), "three .15 .30 .75 (vgr)": ((.15, .30, .75), "vgr"), "three .10 .25 .75 (vgr)": ((.10, .25, .75), "vgr"),
               "three .15 .30 .45 (vgr)": ((.15, .30, .45), "vgr"), "three .15 .30 .60 (vgr)": ((.15, .30, .60), "vgr")}
    print("\nAerodynamic size error % at", SIZES, "um, for air speed that differs between particles by 0.1, 0.3, 1 %")
    for speed in (40, 60, 80, 100):
        for name, (z, order) in layouts.items():
            for u in (.001, .003, .01):
                e = size_error([x*mm for x in z], speed, stamps(speed, order), u); rows.append([speed, name, u, *map(float, e)])
            a = [r[3:] for r in rows[-3:]]
            print(f"{speed:4d} m/s {name:26s}", " | ".join(f"{x[0]:.1f}/{x[1]:.1f}/{x[2]:.1f}" for x in zip(*a)), flush=True)
    write("trio_flight_time", ["m_per_s", "layout", "air_differs", *[f"err_{d}um" for d in SIZES]], rows)
