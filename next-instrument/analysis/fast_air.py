"""What does speeding the air up for flight timing cost in signal?

Same two sheets and six detectors ("mixed" sensors of sensors.py). The fast
versions use a sheet 0.4 mm wide instead of 1 mm, because the squeezed sample
is only about 0.1 mm wide. Photodiode noise per flash is kept constant, which
is a cautious guess.
"""
import numpy as np
import retrieval as R
from experiments import t, write
from sensors import USE, flux, BUILDS

if __name__ == "__main__":
    rows = []; eff, read, excess = BUILDS["mixed"]
    for speed, width in ((3.5, 1.), (50., .4), (100., .4), (150., .4)):
        gain = 3.5/speed/width; e = flux*eff*gain
        bg = e*R.BACKGROUND*R.OMEGA[USE % R.NCH]; s0 = np.sqrt(excess*bg + read**2)
        for d in (.2, .25, .3, .4, .5, .7, 1., 2., 4.):
            rng = np.random.default_rng(int(1000*d)); P = R.population(rng, d, 100)
            g = rng.normal(0, .03, (100, 1)) + rng.normal(0, .03, (100, 3))[:, USE//R.NCH] + rng.normal(0, .08, (100, USE.size))
            s = e*np.exp(R.true_signals(t, P, USE) + g)
            s = np.maximum(s + rng.normal(size=s.shape)*np.sqrt(excess*(s + bg) + read**2), -.5*s0)
            frac = np.sqrt(excess*(np.maximum(s, 0) + bg) + read**2)/(np.maximum(s, 0) + s0)
            li = np.array([np.linalg.inv(np.linalg.cholesky(c)) for c in R.covariance(USE, frac, .08, .03, .03)])
            st, _ = R.smc(t, USE, np.log(s + s0), e, s0, li, 1)
            snr = s/np.sqrt(excess*bg + read**2)
            rows.append([speed, d, *R.summary(P, st)[:3], float(100*np.percentile(abs(np.expm1(st[:, 0] - P[:, 0])), 90)),
                         *[float(100*np.mean(snr[:, USE//R.NCH == w].max(1) > 5)) for w in (0, 1)]])
    write("fast_air", ["air_m_per_s", "d_um", "size_err_pct", "n_err", "absorb_wrong_pct", "size_err_p90_pct",
                       "seen_violet_pct", "seen_red_pct"], rows)
