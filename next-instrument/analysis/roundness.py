"""How far from round must a particle be before the left-right check sees it?

Smooth stretched balls (long axis / short axis from 1.05 to 2), random
directions, 405 and 638 nm. Flagged when 90 left and 90 right differ by more
than 15 % at either colour, about 3.5 times the assumed 3 % error per detector.
"""
import csv, os
from multiprocessing import Pool
import numpy as np
import shapes as sh

RATIOS = (1.05, 1.1, 1.2, 1.5, 2.0); SIZES = (.25, .5, 1.0); COUNT = 24
L, RR = sh.KEYS.index("a90"), sh.KEYS.index("a90_m")


def one(a):
    d, q, i = a; rng = np.random.default_rng([int(d*1000), int(q*100), i]); u = rng.normal(size=3); u /= np.linalg.norm(u)
    out = []
    for wl, m in ((405, 1.54 + .003j), (638, 1.53 + .001j)):
        long = d/2*q**(2/3); short = long/q
        xyz, h = sh.grid(long*1.02, int(np.ceil(2.04*long/sh.step_for(d, wl, m))))
        along = np.tensordot(u, xyz, 1)
        mask = (along/long)**2 + ((xyz**2).sum(0) - along**2)/short**2 <= 1
        h = (np.pi/6*d**3/mask.sum())**(1/3)
        mask = mask[tuple(slice(v.min(), v.max() + 1) for v in np.nonzero(mask))]
        c = sh.solve(mask*m, h, wl/1000); out.append(abs(np.log(c[RR]/c[L])))
    return d, q, max(out)


if __name__ == "__main__":
    with Pool(4) as p: res = p.map(one, [(d, q, i) for d in SIZES for q in RATIOS for i in range(COUNT)], chunksize=2)
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "results", "roundness.csv")
    with open(path, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["d_um", "long_over_short", "tested", "median_left_right_diff_pct", "flagged_pct"])
        for d in SIZES:
            for q in RATIOS:
                v = np.array([r[2] for r in res if r[0] == d and r[1] == q])
                row = [d, q, len(v), round(100*np.median(v), 1), round(100*np.mean(v > .15), 1)]; w.writerow(row); print(*row, sep="\t")
