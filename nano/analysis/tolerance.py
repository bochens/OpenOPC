#!/usr/bin/env python3
"""OpenOPC Nano built with printing and soldering errors: how much signal is left, and what size is still counted.

Draws 200 modules. Every part sits a random distance from its drawn place, up to the limits in ERRORS, all at once.
Uses nano_model.py. Calculated, not measured. Run: python tolerance.py     (about 10 minutes on 4 cores)
"""
from concurrent.futures import ProcessPoolExecutor

import numpy as np

import nano_model as nm

ERRORS = dict(                       # mm, largest error either way
    jet_x=0.2, jet_z=0.2,            # nozzle in its printed seat, along the light and towards the photodiode
    beam=0.25,                       # beam against the middle of the glass rod: the diode's light can start 0.08 mm off centre
    rod=0.15,                        # glass rod along the light
    focus=0.5,                       # focus against the jet, after the builder has set it
    chip_x=0.25, chip_y=0.25, chip_z=0.2)   # photodiode soldered off centre, board screwed down unevenly
STRAY = (0.05, 0.3)                  # uW of stray light on the photodiode, lowest and highest


def one(seed):
    rng = np.random.default_rng(seed)
    e = {k: rng.uniform(-v, v) for k, v in ERRORS.items()}
    m = nm.Nano(shift=(e["jet_x"], 0, e["jet_z"]), rod_x=nm.ROD_X + e["rod"], defocus=e["focus"], off=e["beam"],
                chip=(e["chip_x"], e["chip_y"], e["chip_z"]))
    noise = m.noise(rng.uniform(*STRAY))
    s = m.signal(1.0)
    return s.mean(), s.std() / s.mean(), m.width, noise, nm.size_at(m, .5, nm.PSL, noise), nm.size_at(m, .95, 1.45 + 0j, noise)


def single():
    base = nm.Nano()
    print("One error at a time, at its limit: signal at 1 um, pulse length")
    for name, plus, minus in (("jet towards / away from photodiode", dict(shift=(0, 0, -.2)), dict(shift=(0, 0, .2))),
                              ("jet along the light", dict(shift=(.2, 0, 0)), dict(shift=(-.2, 0, 0))),
                              ("beam above / below the rod's middle", dict(off=.25), dict(off=-.25)),
                              ("rod along the light", dict(rod_x=nm.ROD_X + .15), dict(rod_x=nm.ROD_X - .15)),
                              ("focus", dict(defocus=.5), dict(defocus=-.5)),
                              ("photodiode along the light", dict(chip=(.25, 0, 0)), dict(chip=(-.25, 0, 0))),
                              ("photodiode along the air", dict(chip=(0, .25, 0)), dict(chip=(0, -.25, 0)))):
        out = []
        for kw in (plus, minus):
            k = nm.Nano(**kw)
            out.append("%+4.0f%% %+4.0f%%" % (100 * (k.signal(1.).mean() / base.signal(1.).mean() - 1), 100 * (k.width / base.width - 1)))
        print("   %-38s" % name + "   ".join(out))


def main(n=200):
    single()
    with ProcessPoolExecutor(4) as pool:
        got = np.array(list(pool.map(one, range(n), chunksize=5)))
    base = nm.Nano()
    print("\n%d modules with all errors at once" % n)
    q = lambda k: np.percentile(got[:, k], [5, 50, 95])
    print("                                             worst 5%%   middle   best 5%%    as drawn")
    print("   signal of a 1 um bead (nA)               %8.2f %8.2f %8.2f %10.2f" % (*q(0), base.signal(1.).mean()))
    print("   spread of the signal across the jet (%%)  %8.1f %8.1f %8.1f %10.1f" % (*(100 * q(1))[::-1], 100 * base.signal(1.).std() / base.signal(1.).mean()))
    print("   pulse length (us)                        %8.1f %8.1f %8.1f %10.1f" % (*q(2)[::-1], base.width))
    print("   half of the latex beads counted at (um)  %8.2f %8.2f %8.2f" % tuple(q(4)[::-1]))
    print("   95%% counted, n = 1.45, at (um)           %8.2f %8.2f %8.2f" % tuple(q(5)[::-1]))
    print("   modules that count 95%% of 0.5 um particles (n = 1.45): %.0f%%" % (100 * (got[:, 5] <= .5).mean()))
    return got


if __name__ == "__main__":
    main()
