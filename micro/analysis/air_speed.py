"""How fast does the air go with this fan, and does OpenOPC Micro still pass the sizing test at that speed?

    python air_speed.py

First part: the pressure curve and its tolerance are from the fan's data sheet (Delta BFB0305HA-C). The path's pressure comes from
3D airflow simulations. Most of the fan's pressure drops across one small hole, so that fans that differ make little difference.
Second part: the shared sizing test on the drawn parts, at several speeds, each with several sets of random numbers.
"""
import math
import multiprocessing

import numpy as np
from scipy.optimize import brentq

import paths  # noqa: F401
import sizing as Z
from traced_light import ins

RHO = 1.2                          # kg/m3
FULL_PA = 71.0                     # Pa at 5 V and no flow: 7.24 mm of water
FULL_FLOW = 0.041e6 / 60           # cm3/s with nothing in the way
CURVE = (0, .244, .488, .732, 1), (1, .829, .615, .345, 0)       # flow and pressure, as shares of the two above
SPIN = 0.2                         # the maker lets the speed differ by this share. Pressure goes with its square
HOLE, HOLE_CD = 1.1, 0.69          # mm, the hole that sets the flow, and its flow factor from the simulation
VENTS, VENT_D = 2, 1.7             # holes that let the fan pull room air through the box, mm
ROOM_IN = 60.0                     # mm2, openings where room air enters the box
GOAL = 2.4                         # m/s in the slot, the design speed
AREA = 1.6 * 0.7                   # mm2, slot
FILTER = 3.4 / 35.6                # cm3/s of clean air for each Pa across the filter
LOW, HIGH = 0.75, 1.4              # times the design speed at the laser that this project claims
SEEDS = range(1, 7)


def inlet_pa(q):
    """Funnel and slot. The simulations gave 23.7 Pa at 2.67 cm3/s and 34.1 Pa at 3.5 cm3/s."""
    return 6.12 * q + 1.035 * q * q


def at_laser(slot):
    """Mean speed where the air meets the laser, as a multiple of the design. The simulations gave 1 at 2.4 m/s and 1.59 at 3.6 m/s."""
    return slot / GOAL if slot < GOAL else 1 + 0.59 * (slot - GOAL) / 1.2


def flows(full_pa, hole=HOLE):
    """Pa at the fan's intake; cm3/s through the slot, the filter and the box; Pa below the room in the box"""
    through_hole = HOLE_CD * math.pi / 4 * hole**2
    through_vents = 0.7 * VENTS * math.pi / 4 * VENT_D**2

    def path(pa):
        vent = through_vents * math.sqrt(2 * pa / RHO)
        box = (vent / (0.62 * ROOM_IN))**2 * RHO / 2

        def clean(q):
            return FILTER * max(inlet_pa(q) - box, 0)

        def left(q):                                   # 7.3 Pa in chamber, cup and duct at 6.07 cm3/s
            total = q + clean(q)
            return inlet_pa(q) + 7.3 * (total / 6.07)**2 + (total / through_hole)**2 * RHO / 2 - pa
        q = brentq(left, 1e-3, 30)
        return q, clean(q), vent, box

    pa = brentq(lambda p: p - full_pa * np.interp(sum(path(p)[:3]) / FULL_FLOW, *CURVE), 0.5, full_pa)
    return (pa, *path(pa))


def sizing_test(job):
    """The shared sizing test at a multiple k of the design speed, with its own set of random numbers."""
    k, seed = job
    speed, span, flow, rng = ins.speed, ins.speed_range, ins.flow, np.random.default_rng
    ins.speed, ins.speed_range, ins.flow = speed * k, tuple(v * k for v in span), flow * k
    Z.np.random.default_rng = lambda _=None: rng(seed)             # the test itself always starts from 1
    rows = Z.verdict(Z.test(ins, quick=True))
    Z.np.random.default_rng = rng
    ins.speed, ins.speed_range, ins.flow = speed, span, flow
    return rows


def told_apart(k, n=20000):
    """The test's rule for telling sizes apart, with n particles for each size in place of 300. That leaves out most of the luck.
    [(size, ratio)]"""
    speed, span, flow = ins.speed, ins.speed_range, ins.flow
    ins.speed, ins.speed_range, ins.flow = speed * k, tuple(v * k for v in span), flow * k
    op, spheres, rows = Z.Optics(ins), "calibration spheres", []
    tables = {name: op.table(f, Z.C.GRID)[0] for name, f in Z.C.PARTICLES.items()}
    run = Z.Run(op, tables, Z.C.CASES["expected"], np.random.default_rng(1))
    ratios = np.geomspace(1.03, 6, 70)
    for d in (d for d in Z.C.SIZES if ins.claimed[0] <= d <= ins.claimed[1] / 1.6):
        top, right = np.percentile(run.sizes(spheres, d, n), 90), []
        for r in ratios:
            right.append(100 * np.mean(run.sizes(spheres, d * r, n) > top))
            if len(right) > 2 and min(right[-3:]) > 90:
                break
        rows.append((d, ratios[len(right) - 3]))
    ins.speed, ins.speed_range, ins.flow = speed, span, flow
    return rows


if __name__ == "__main__":
    print("fan                 supply  intake   slot                 at the laser   clean air   room air through the box")
    for name, spin, volt in (("slowest allowed", 1 - SPIN, 4.75), ("slowest allowed", 1 - SPIN, 5), ("usual", 1, 5), ("fastest allowed", 1 + SPIN, 5), ("fastest allowed", 1 + SPIN, 5.25)):
        pa, q, clean, vent, box = flows(FULL_PA * (spin * volt / 5)**2)
        k = at_laser(q / AREA)
        print("%-18s  %.2f V  %3.0f Pa  %.2f cm3/s, %.2f m/s  %.2f times     %.1f cm3/s   %2.0f cm3/s, box %.1f Pa below the room  %s"
              % (name, volt, pa, q, q / AREA, k, clean, vent, box, "ok" if LOW <= k <= HIGH else "OUTSIDE"))
    print("speeds at the laser that this project claims: %.2f to %.2f times the design" % (LOW, HIGH))
    print("\nsizing test on the drawn parts, expected case", flush=True)
    todo = [(k, seed) for k in (LOW, 1.0, HIGH) for seed in SEEDS]
    with multiprocessing.get_context("fork").Pool() as pool:
        rows = dict(zip(todo, pool.map(sizing_test, todo, chunksize=1)))
        many = dict(zip((LOW, 1.0, HIGH), pool.map(told_apart, (LOW, 1.0, HIGH), chunksize=1)))
    for k in (LOW, 1.0, HIGH):
        r = [rows[k, seed] for seed in SEEDS]
        print("%.2f times: %d of %d runs pass; smallest size %.3f um, size error %.1f%%, sizes told apart from a ratio of %.2f (worst run, limit 1.6)"
              % (k, sum(all(x[-1] for x in q) for q in r), len(r), max(q[0][1] for q in r), max(q[2][1] for q in r), max(q[3][1] for q in r)))
    print("\nsizes told apart, with 20,000 particles for each size in place of 300")
    for k, r in many.items():
        d, ratio = max(r, key=lambda x: x[1])
        print("%.2f times: from a ratio of %.2f, at %g um (limit 1.6)" % (k, ratio, d))
