"""Does the choice of light sensor change the smallest usable size?

Chosen layout, 405 and 638 nm. Three builds:
  photodiodes   everywhere, with the noise calculated for version 1
  mixed         photodiode on the bright forward ring, small-pixel silicon
                photomultipliers (18 % at 405, 9 % at 638 nm) at the sides
  plain SiPM    everywhere, no upper limit (used in the layout comparison)
"""
import numpy as np
import retrieval as R, scattering as sc
from experiments import t, write

USE = R.LAYOUTS["2 colours, 6 detectors (chosen)"]
flux = (R.electrons_per_um2()/R.EFFICIENCY*0.6)[USE//R.NCH]       # photons at the sensor per um2
ring = np.array([sc.NAMES[c % R.NCH] == "fwd" for c in USE]); blue = USE//R.NCH == 0
PD = np.where(blue, .55, .8); SP = np.where(blue, .18, .09)
READ = 0.25e-9*R.TRANSIT_S/1.602e-19                               # electrons rms, version 1 amplifier
BUILDS = {"photodiodes": (PD, np.full(USE.size, READ), np.ones(USE.size)),
          "mixed": (np.where(ring, PD, SP), np.where(ring, READ, 30.), np.where(ring, 1., 1.3)),
          "plain SiPM": (R.EFFICIENCY[USE//R.NCH]/.6, np.full(USE.size, 5.), np.full(USE.size, 1.3))}

if __name__ == "__main__":
    print(f"photodiode noise {READ:.0f} electrons"); rows = []
    for name, (eff, read, excess) in BUILDS.items():
        e = flux*eff; bg = e*R.BACKGROUND*R.OMEGA[USE % R.NCH]; s0 = np.sqrt(excess*bg + read**2)
        for d in (.13, .16, .2, .25, .3, .4, .5, .8, 1.2, 2., 4.):
            rng = np.random.default_rng(int(1000*d)); P = R.population(rng, d, 80)
            g = rng.normal(0, .03, (80, 1)) + rng.normal(0, .03, (80, 3))[:, USE//R.NCH] + rng.normal(0, .03, (80, USE.size))
            s = e*np.exp(R.true_signals(t, P, USE) + g)
            s = np.maximum(s + rng.normal(size=s.shape)*np.sqrt(excess*(s + bg) + read**2), -.5*s0)
            frac = np.sqrt(excess*(np.maximum(s, 0) + bg) + read**2)/(np.maximum(s, 0) + s0)
            li = np.array([np.linalg.inv(np.linalg.cholesky(c)) for c in R.covariance(USE, frac, .03, .03, .03)])
            st, _ = R.smc(t, USE, np.log(s + s0), e, s0, li, 1)
            seen = np.mean((s/np.sqrt(excess*bg + read**2)).max(1) > 5)*100
            rows.append([name, d, float(seen), *R.summary(P, st), float(np.median(s.max(1)))])
    write("sensors", ["build", "d_um", "seen_pct", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct", "largest_signal_e"], rows)
