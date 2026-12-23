"""Does the sizing survive the smaller forward ring that shared lenses need?

A lens that catches 12 to 30 degrees blurs too much to hide the nozzle tip
(see shared_optics.py). This checks a 12 to 18 degree ring, which
ordinary achromatic lenses can image sharply, at 100 m/s.
"""
import sys
import numpy as np
import scattering as sc

RING = float(sys.argv[1]) if len(sys.argv) > 1 else 18.
sc.CHANNELS["fwd"] = sc.CollectionChannel("fwd", *sc._ring(12, RING))
import retrieval as R
R.TABLE = f"/tmp/openopc_ring{RING:.0f}.npz"
from experiments import t, write
from sensors import USE, flux, BUILDS

if __name__ == "__main__":
    rows = []; gain = 3.5/100/.4
    for build in BUILDS:
        eff, read, excess = BUILDS[build]
        e = flux*eff*gain; bg = e*R.BACKGROUND*R.OMEGA[USE % R.NCH]; s0 = np.sqrt(excess*bg + read**2)
        for d in (.25, .3, .4, .5, .7, 1., 2., 4.):
            rng = np.random.default_rng(int(1000*d)); P = R.population(rng, d, 100)
            g = rng.normal(0, .03, (100, 1)) + rng.normal(0, .03, (100, 3))[:, USE//R.NCH] + rng.normal(0, .08, (100, USE.size))
            s = e*np.exp(R.true_signals(t, P, USE) + g)
            s = np.maximum(s + rng.normal(size=s.shape)*np.sqrt(excess*(s + bg) + read**2), -.5*s0)
            frac = np.sqrt(excess*(np.maximum(s, 0) + bg) + read**2)/(np.maximum(s, 0) + s0)
            li = np.array([np.linalg.inv(np.linalg.cholesky(c)) for c in R.covariance(USE, frac, .08, .03, .03)])
            st, _ = R.smc(t, USE, np.log(s + s0), e, s0, li, 1)
            rows.append([RING, build, d, *R.summary(P, st)[:2], float(100*np.percentile(abs(np.expm1(st[:, 0] - P[:, 0])), 90))])
    write(f"ring_{RING:.0f}", ["ring_outer_deg", "sensors", "d_um", "size_err_pct", "n_err", "size_err_p90_pct"], rows)
