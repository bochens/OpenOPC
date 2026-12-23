#!/usr/bin/env python3
"""How OpenOPC Light keeps its air flows steady when a hose, a filter or a dryer is put in front of it.

Two equal pumps in a row move the air. Short steel tubes, glued into the air manifold, set the split:
  all the air, between the lower filter and the air bottle: 21 gauge, 25.4 mm long. It keeps the pumps' pulses away from the laser
  clean air, on its way back round the jet: 23 gauge, 12.7 mm
  sample air, on its way out: 23 gauge, 32.4 mm, and then 18 gauge, 25.4 mm, across which the flow sensor reads
The firmware holds the sample flow, read from the one flow sensor. The clean air follows, because the pressure
behind the two 23 gauge tubes is many times larger than anything a normal sampling line adds.
Calculated, not measured. SI units inside; only numpy is needed.
"""
import numpy as np

from housing_checks import FILTER, INLET_TUBE, PUMP_FREE, PUMP_LEAK, RHO, SAMPLE, store, tube

BORE = {18: 0.838, 21: 0.514, 23: 0.337}                                  # mm
ALL, CLEAN, OUT, METER = (21, 25.4), (23, 12.7), (23, 32.4), (18, 25.4)      # gauge and length in mm
JACKET = tube(35, 2.6)[0] + 5e6         # channels and the ring of holes in the nozzle, Pa s/m3
PUMP_LIMIT = 2500.0                     # Pa across one pump, the maker's limit for running all day
TOP_SPEED = 4.7 / 6                     # the board gives each pump at most 4.7 V of its 6 V


def needle(kind, q, size=1.0):
    """Pressure drop: friction, plus the air speeding up at the mouth and settling after the end."""
    bore = BORE[kind[0]] * size
    speed = q / (np.pi / 4 * (bore * 1e-3) ** 2)
    return tube(kind[1], bore)[0] * q + 2.2 * 0.5 * RHO * speed ** 2


def chamber(sample, total, outside):
    """Suction in the light chamber: what hangs on the inlet, the inlet tube, the nozzle tip and the air's speed."""
    speed = total / (np.pi * 0.85e-3 ** 2)
    return outside(sample) + tube(*INLET_TUBE)[0] * sample + tube(12, 1.7)[0] * total + 0.5 * RHO * speed ** 2


def run(outside, dirty=1.0, size=(1.0, 1.0), pumps=2):
    """Total flow, pressure across all pumps together, across the hardest working one, and its share of full speed."""
    behind = needle(OUT, SAMPLE, size[1]) + needle(METER, SAMPLE)       # above room pressure, held by the firmware
    low, high = 0.0, 3e-5
    for _ in range(80):
        clean = (low + high) / 2
        uses = needle(CLEAN, clean, size[0]) + JACKET * clean - chamber(SAMPLE, SAMPLE + clean, outside)
        low, high = (clean, high) if uses < behind else (low, clean)
    total = SAMPLE + clean
    rise = behind + chamber(SAMPLE, total, outside) + 2 * dirty * FILTER * total + needle(ALL, total)
    each = rise / 2 if pumps == 2 else rise + PUMP_LEAK * total       # a stopped pump only lets air slip past its vanes
    return total, rise, each, (total + each / PUMP_LEAK) / PUMP_FREE


def ripple(freq, swing, bottle=9.0, shell=4.0, between=1.0):
    """Swing of the jet and of the sample as shares of their means. swing: m3/s for each of the two pumps, beating together."""
    s = 2j * np.pi * freq
    total = run(lambda q: 0)[0]
    slope = lambda kind, q: (needle(kind, q * 1.001) - needle(kind, q * 0.999)) / (0.002 * q)
    inertia = lambda length, bore: s * tube(length, bore)[1]
    y_in = 1 / (tube(*INLET_TUBE)[0] + inertia(*INLET_TUBE))
    y_all = 1 / (slope(ALL, total) + inertia(ALL[1], BORE[ALL[0]]))
    y_clean = 1 / (slope(CLEAN, total - SAMPLE) + JACKET + inertia(35, 2.6) + inertia(CLEAN[1], BORE[CLEAN[0]]))
    y_out = 1 / (slope(OUT, SAMPLE) + slope(METER, SAMPLE) + inertia(METER[1], BORE[METER[0]]) + inertia(OUT[1], BORE[OUT[0]]))
    # nodes: chamber, after the lower filter, bottle, between the pumps, after the pumps, after the upper filter
    links = [(0, 1, 1 / FILTER), (1, 2, y_all), (2, 3, 1 / PUMP_LEAK), (3, 4, 1 / PUMP_LEAK), (4, 5, 1 / FILTER), (5, 0, y_clean)]
    a = np.diag(np.array([y_in + s * store(12 + shell), s * store(shell), s * store(bottle), s * store(between),
                          s * store(3 + shell), y_out + s * store(shell + 1)], complex))
    for m, n, y in links:
        a[m, m] += y
        a[n, n] += y
        a[m, n] -= y
        a[n, m] -= y
    p = np.linalg.solve(a, np.array([0, 0, -swing, 0, swing, 0], complex))
    return abs(-p[0] * y_in + (p[5] - p[0]) * y_clean) / total, abs(p[0] * y_in) / SAMPLE


def hose(metres, bore):
    return lambda q: tube(metres * 1000, bore)[0] * q


def part(pascal):
    """Something whose maker gives a pressure drop at 1 cm3/s; taken as proportional to the flow."""
    return lambda q: pascal * q / 1e-6


CASES = [
    ("open air", []),
    ("1 m of hose, 4.8 mm bore", [hose(1, 4.8)]),
    ("10 m of hose, 4.8 mm bore", [hose(10, 4.8)]),
    ("5 m of thin hose, 3.2 mm bore", [hose(5, 3.2)]),
    ("a zero filter", [part(53)]),
    ("a membrane dryer, 1.2 m", [part(50)]),
    ("filter, dryer and 5 m of thin hose", [part(53), part(50), hose(5, 3.2)]),
    ("the same, filter 5 times clogged", [part(265), part(50), hose(5, 3.2)]),
]


if __name__ == "__main__":
    base = run(lambda q: 0)[0]
    print("Pressure behind the split: %.0f Pa. Total flow in open air: %.2f cm3/s" % (needle(OUT, SAMPLE) + needle(METER, SAMPLE), base * 1e6))
    print("The flow sensor reads %.0f Pa at 1 cm3/s and %.0f Pa at 1.5 (it can read 125)" % (needle(METER, SAMPLE), needle(METER, 1.5 * SAMPLE)))
    print("%-38s %9s %8s %11s %14s %7s" % ("In front of the inlet", "extra Pa", "sample", "jet speed", "Pa each pump", "speed"))
    for name, parts in CASES:
        outside = lambda q: sum(f(q) for f in parts)
        total, rise, each, speed = run(outside)
        print("%-38s %9.0f %8.2f %+10.1f%% %14.0f %6.0f%%" % (name, outside(SAMPLE), SAMPLE * 1e6, 100 * (total / base - 1), each, 100 * speed))
    worst = lambda q: part(103)(q) + hose(5, 3.2)(q)
    for name, key in (("Own filters twice as tight, worst line in front", dict(dirty=2)), ("One pump stopped, open air", dict(pumps=1))):
        total, rise, each, speed = run(worst if "dirty" in key else (lambda q: 0), **key)
        print("%s: %.0f Pa across the working pump (all day limit %.0f), %.0f%% speed of %.0f%% possible" % (name, each, PUMP_LIMIT, 100 * speed, 100 * TOP_SPEED))
    low, high = 0, 20000
    for _ in range(60):
        mid = (low + high) / 2
        low, high = (mid, high) if run(lambda q: mid)[2] < PUMP_LIMIT else (low, mid)
    print("The pumps reach their all day limit with %.0f Pa in front of the inlet" % low)
    print("Bores 3%% off, one up and one down: total flow %+.0f%% or %+.0f%%" % tuple(
        100 * (run(lambda q: 0, size=z)[0] / base - 1) for z in ((1.03, 0.97), (0.97, 1.03))))
    moved = run(lambda q: 0)[3] * PUMP_FREE
    for low, high in ((5, 30), (30, 500)):
        r = np.array([ripple(f, 0.1 * moved) for f in np.geomspace(low, high, 100)])
        print("Pump pulses of 10%%, both pumps in step, %d to %d a second: jet swings at most %.1f%%, sample %.1f%%" % (low, high, *(100 * r.max(0))))
