"""Detected electrons per particle, and which sensor can cover which sizes."""
import numpy as np
import retrieval as R, scattering as sc

w = (*sc.theta_weights(), *sc.angular_functions(140, np.cos(sc.THETA)))
CH = ("fwd", "a45", "a90", "a135", "tilt")
D = (.1, .15, .2, .3, .5, 1, 2, 5)
photons = R.electrons_per_um2()/R.EFFICIENCY*0.6     # reaching the sensor, 60 % optics
# silicon photomultiplier: 3 mm, 4774 cells, each needs about 0.1 us to recover
SIPM_MAX = 4774*R.TRANSIT_S/0.1e-6*0.1               # stay below 10 % of cells busy
PD_NOISE = 3.1e4                                      # version 1's 0.25 nA over a 20 us pulse
if __name__ == "__main__":
    print(f"SiPM stays linear to about {SIPM_MAX:.0f} electrons; photodiode noise {PD_NOISE:.0f}")
    for j, wl in enumerate(sc.WAVELENGTHS[:2]):
        c = np.array([sc.collected(d, 1.50 + .001j, wl, *w)[0] for d in D])
        for eff, label in ((R.EFFICIENCY[j]/.6, "SiPM"), (.55 if j == 0 else .8, "photodiode")):
            print(wl, "nm", label, "electrons at", D, "um")
            for k in CH:
                e = c[:, sc.NAMES.index(k)]*photons[j]*eff
                print("  %-5s" % k, " ".join(f"{v:9.2e}" for v in e), " bg %.0f" % (R.BACKGROUND*R.OMEGA[sc.NAMES.index(k)]*photons[j]*eff))
