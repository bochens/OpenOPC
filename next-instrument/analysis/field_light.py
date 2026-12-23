"""How much light can a field version lose before sizing suffers?

A field version may bring both colours in through one glass fibre, which loses
light when coupling and slowly darkens at 405 nm. Same chosen layout as
shared_layout.py: 12 to 18 degree ring, mixed sensors, 100 m/s.
"""
import numpy as np
import shared_layout as L
import retrieval as R
from experiments import t, write

CASES = {"design": (1, 1), "fibre, new": (.4, .4), "fibre, violet aged": (.2, .4)}  # violet, red

if __name__ == "__main__":
    rows = []; eff, read, excess = L.BUILDS["mixed"]
    for name, light in CASES.items():
        e = L.flux*eff*3.5/100/.4*np.array([*light, 1])[L.USE//R.NCH]
        bg = e*R.BACKGROUND*R.OMEGA[L.USE % R.NCH]; s0 = np.sqrt(excess*bg + read**2)
        for d in (.25, .3, .4, .5, 1., 2.):
            rng = np.random.default_rng(int(1000*d)); P = R.population(rng, d, 100)
            g = rng.normal(0, .03, (100, 1)) + rng.normal(0, .03, (100, 3))[:, L.USE//R.NCH] + rng.normal(0, .08, (100, L.USE.size))
            s = e*np.exp(R.true_signals(t, P, L.USE) + g)
            s = np.maximum(s + rng.normal(size=s.shape)*np.sqrt(excess*(s + bg) + read**2), -.5*s0)
            frac = np.sqrt(excess*(np.maximum(s, 0) + bg) + read**2)/(np.maximum(s, 0) + s0)
            li = np.array([np.linalg.inv(np.linalg.cholesky(c)) for c in R.covariance(L.USE, frac, .08, .03, .03)])
            st, _ = R.smc(t, L.USE, np.log(s + s0), e, s0, li, 1)
            rows.append([name, d, *R.summary(P, st)[:2], float(100*np.percentile(abs(np.expm1(st[:, 0] - P[:, 0])), 90))])
    write("field_light", ["light", "d_um", "size_err_pct", "n_err", "size_err_p90_pct"], rows)
