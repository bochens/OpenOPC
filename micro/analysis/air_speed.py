"""How fast does the air go with this fan, and does OpenOPC Micro still pass the sizing test at that speed?

    python air_speed.py

First part: the blower's pressure is known only from sellers' tables, so it is given as a range. The resistor and the fuse
in its cable lower its voltage. The pressure that the air path needs comes from two 3D airflow simulations.
Second part: the shared sizing test on the drawn parts, at several speeds, each with three sets of random numbers.
"""
import math

import numpy as np

import paths  # noqa: F401
import sizing as Z
from traced_light import ins

FULL_PA = (72, 114)                # Pa at 5 V and no flow: scaled from one seller's table, claimed by another
FULL_A = 0.2                       # A at 5 V, from the label
OHM, FUSE_OHM, FUSE_A = 18.0, 1.7, 0.125     # resistor and fuse in the fan's cable
KEEP = 0.96                        # share of the pressure left at this small flow, assumed
GOAL = 2.4                         # m/s in the slot, the design speed
AREA = 1.6 * 0.7                   # mm2, slot
LIMIT = 1.3                        # times the design speed at the laser. Above it, sizes near 1 um can no longer be told apart in every run


def volts(supply, ohm):
    """Fan voltage. The fan's current is taken to rise with the square of its voltage."""
    a = ohm * FULL_A / 25
    return (-1 + math.sqrt(1 + 4 * a * supply)) / (2 * a)


def at_laser(slot):
    """Mean speed where the air meets the laser, as a multiple of the design. The simulations gave 1 at 2.4 m/s and 1.59 at 3.6 m/s."""
    return slot / GOAL if slot < GOAL else 1 + 0.59 * (slot - GOAL) / 1.2


def slot_speed(pa):
    """Path: 10.6 q + 1.11 q^2 Pa, with q in cm3/s, through 36 Pa at 2.4 m/s and 60 Pa at 3.6 m/s."""
    q = (-10.6 + math.sqrt(10.6**2 + 4 * 1.11 * pa)) / 2.22
    return q / AREA


if __name__ == "__main__":
    print("resistor  supply  fan               weakest fan                             strongest fan")
    for ohm in (12, 15, 18, 22):
        for supply in (5.0, 4.75):
            v = volts(supply, ohm + FUSE_OHM)
            text = []
            for full in FULL_PA:
                pa = full * (v / 5)**2 * KEEP
                slot = slot_speed(pa)
                text.append("%3.0f Pa, slot %.2f m/s, laser %.2f times" % (pa, slot, at_laser(slot)))
            print("%5.0f ohm  %.2f V  %.2f V, %3.0f mA   " % (ohm, supply, v, 1000 * FULL_A * (v / 5)**2) + "   ".join(text))
    short = 5 / (OHM + FUSE_OHM)
    print("with %.0f ohm and the blower shorted: %.2f A, %.1f times the %.3f A fuse; %.1f W in the resistor until it opens" % (OHM, short, short / FUSE_A, FUSE_A, short**2 * OHM))
    print("highest speed at the laser that this project claims: %.1f times the design" % LIMIT)
    print("\nsizing test on the drawn parts, expected case")
    speed, span, flow = ins.speed, ins.speed_range, ins.flow
    for k in (0.75, 0.85, 1.0, 1.15, 1.3, 1.6):
        ins.speed, ins.speed_range, ins.flow = speed * k, tuple(v * k for v in span), flow * k
        ok, worst = [], 0
        for seed in (1, 2, 3):
            rng = np.random.default_rng
            Z.np.random.default_rng = lambda _=None, seed=seed: rng(seed)       # the test itself always starts from 1
            rows = Z.verdict(Z.test(ins, quick=True))
            Z.np.random.default_rng = rng
            ok.append(all(r[-1] for r in rows))
            worst = max(worst, rows[3][1])
        print("%.2f times: %d of 3 runs pass; smallest size %.3f um, size error %.1f%%, sizes told apart from a ratio of %.2f (worst run, limit 1.6)" % (k, sum(ok), rows[0][1], rows[2][1], worst), flush=True)
