#!/usr/bin/env python3
"""Rough checks of the version 1 housing: pump pulses, air leaks, heat, drift and tolerances.

Hand-calculation models, meant to show which problems are big. Nothing here is a measurement.
SI units inside the functions. Only numpy is needed.
"""
import numpy as np

from nozzle_shadow import share

RHO, MU, GAMMA_P = 1.2, 1.81e-5, 1.4 * 101325


# --- Pump pulses ------------------------------------------------------------------------------
# Air behaves like an electrical circuit here: filters and valves resist flow, volumes store air,
# and air in a narrow tube has inertia.
FILTER = 1.4e3 / 3e-6          # Pa s/m3, 25 mm filter: 1.4 kPa at 3 cm3/s
SAMPLE, CLEAN = 1e-6, 2e-6     # m3/s


def store(cm3):
    return cm3 * 1e-6 / GAMMA_P


def tube(length, bore):
    """Resistance and inertia of a round tube, laminar flow, sizes in mm."""
    length, bore = length * 1e-3, bore * 1e-3
    return 128 * MU * length / (np.pi * bore**4), RHO * length / (np.pi / 4 * bore**2)


def small_hole(bore, length):
    """Pressure swing per flow swing of a small hole carrying the mean flow, Pa s/m3, sizes in mm."""
    q = SAMPLE + CLEAN
    speed = q / (np.pi / 4 * (bore * 1e-3)**2)
    return tube(length, bore)[0] + 2 * 1.5 * 0.5 * RHO * speed**2 / q


def ripple(freq, pump_ripple, damper=0.0, hole=None, pump_flow=40e-6):
    """Ripple of the air through the laser and of the sample alone, as shares of their means.

    pump_ripple is the pump's flow swing in m3/s. damper is the volume of each damper room, cm3: one sits
    between the first filter and the pump's loop, one between the loop and the second filter. hole is
    the bore in mm of a 3 mm long small hole between each room and the loop.
    Nodes: chamber, inlet room, loop inlet, loop outlet, outlet room, manifold. Room air is zero.
    """
    s = 2j * np.pi * freq
    inlet_r, inlet_l = tube(40, 2.16)
    jacket_r, jacket_l = tube(80, 3.0)
    flow_tube_r, flow_tube_l = tube(600, 1.6)
    snub = 1 / small_hole(hole, 3) if hole else 1e-5
    links = [(0, 1, 1 / FILTER), (1, 2, snub), (3, 4, snub), (4, 5, 1 / FILTER),
             (2, 3, (pump_flow - SAMPLE - CLEAN) / 2.9e3),
             (5, 0, 1 / (jacket_r + 60 / CLEAN + s * jacket_l))]          # clean-air screw drops about 60 Pa
    y_in = 1 / (inlet_r + s * inlet_l)
    to_room = [y_in + s * store(12), s * store(1 + damper), s * store(3), s * store(3), s * store(1 + damper),
               1 / (flow_tube_r + s * flow_tube_l) + s * store(3)]
    a = np.diag(np.array(to_room, complex))
    for m, n, y in links:
        a[m, m] += y
        a[n, n] += y
        a[m, n] -= y
        a[n, m] -= y
    b = np.zeros(6, complex)
    b[2], b[3] = -pump_ripple, pump_ripple
    p = np.linalg.solve(a, b)
    jet = -p[0] * y_in + (p[5] - p[0]) * links[5][2]
    return abs(jet) / (SAMPLE + CLEAN), abs(p[0] * y_in) / SAMPLE


# --- Air leaks --------------------------------------------------------------------------------
def slot_leak(width, gap, length):
    """cm3/s per Pa through a flat slot, sizes in mm."""
    return width * 1e-3 * (gap * 1e-3)**3 / (12 * MU * length * 1e-3) * 1e6


def chamber_suction():
    """Pa below room pressure in the light chamber: inlet tube, nozzle tip and speed."""
    r, _ = tube(40, 2.16)
    tip, _ = tube(12, 1.7)
    speed = (SAMPLE + CLEAN) / (np.pi * 0.85e-3**2)
    return r * SAMPLE + tip * (SAMPLE + CLEAN) + 0.5 * RHO * speed**2


# --- Heat -------------------------------------------------------------------------------------
def box_rise(watts, h_in=7.0, h_out=9.0):
    """Air temperature rise inside the closed cover, K. h counts convection and radiation, W/m2K."""
    w, d, tall, wall, k = 0.1765, 0.1216, 0.083, 0.003, 0.2
    area = 2 * w * d + 2 * (w + d) * tall
    return watts * (1 / h_in + wall / k + 1 / h_out) / area


def laser_rise(watts, k=0.15, h=8.0):
    """Laser holder above the air in the box, K, for a holder clamped in the printed block.

    k: printed plastic, W/mK, lower than solid because of the infill.
    """
    length, r_in, r_out, side = 0.030, 0.006, 0.0147, 0.026
    gap = 0.075e-3 / 0.026 / (2 * np.pi * r_in * length)
    through = np.log(r_out / r_in) / (2 * np.pi * k * length)
    run = np.sqrt(k * (side**2 - np.pi * 0.0091**2) / (h * 4 * side))     # how far heat spreads along the block
    surface = 1 / (h * 4 * side * (length + 2 * run))
    return watts * (gap + through + surface)



def strip_path(width=7e-3, thick=1e-3, along=0.024, plate=27e-4, k=200, h=8.0):
    """K/W from the laser holder to the box air through the bent aluminium strip."""
    paste = 0.2e-3 / 0.8 / (3e-3 * 0.022)            # thermal epoxy, 0.2 mm thick over a 3 mm wide line
    return paste + along / (k * width * thick) + 1 / (h * plate)


if __name__ == "__main__":
    print("1. Pump pulses: swing of the air through the laser, percent of its mean (sample tube alone in brackets)")
    layouts = [("no damper", 0, None), ("30 cm3 rooms", 30, None), ("with 0.6 mm holes", 30, 0.6)]
    print("   %-26s" % "pump" + "".join("%22s" % x[0] for x in layouts))
    # Swing sizes come from adding up one, two or three half-wave pump strokes that average 40 cm3/s.
    for name, f, q in [("one chamber, 40 Hz", 40, 60e-6), ("one chamber, 80 Hz", 80, 60e-6),
                       ("two chambers, 80 Hz", 80, 27e-6), ("two chambers, 160 Hz", 160, 27e-6),
                       ("three chambers, 120 Hz", 120, 6e-6), ("three chambers, 240 Hz", 240, 6e-6)]:
        row = "   %-26s" % name
        for _, v, hole in layouts:
            row += "%13.1f (%5.1f)" % tuple(100 * x for x in ripple(f, q, v, hole))
        print(row)

    dp = chamber_suction()
    print("\n2. Leaks into the light chamber, which sits about %.0f Pa below room pressure" % dp)
    rows = [("round the lens tube, 0.1 mm gap", slot_leak(np.pi * 18, 0.1, 31)),
            ("same, tube pushed to one side", 2.5 * slot_leak(np.pi * 18, 0.1, 31)),
            ("round the lens, three glue dots, 0.1 mm gap", slot_leak(np.pi * 12.5, 0.1, 1.13)),
            ("one 0.3 mm pinhole through 3 mm of plastic", 1e6 / tube(3, 0.3)[0])]
    for name, c in rows:
        print("   %-46s %.4f cm3/s per Pa, %5.1f%% of the 1 cm3/s sample" % (name, c, 100 * c * dp))

    print("\n3. Heat")
    for name, w in (("usual, about 2 W", 2.0), ("pump at full load, 4 W", 4.0)):
        print("   box air above the room, %-24s %.0f K" % (name, box_rise(w)))
    for name, w in (("130 mA", 0.13 * 2.5 - 0.06), ("150 mA, high-voltage diode", 0.15 * 3.0 - 0.06)):
        print("   laser holder above the box air, %-27s %.0f K in plastic, %.0f K with the cooling strip"
              % (name, laser_rise(w), w / (w / laser_rise(w) + 1 / strip_path())))

    print("\n4. Drift of the optical line")
    cte = 60e-6
    print("   20 K warmer: mirror distance grows %.0f um, lens to jet %.0f um" % (14.3e3 * cte * 20, 49.2e3 * cte * 20))
    bend = cte * 5 / 26
    print("   top 5 K warmer than bottom: line moves %.0f um up or down at the jet" % (1e3 * (bend * 25 * 50 + 0.5 * bend * 49**2)))

    print("\n5. Print tolerances: share of mirror light on the photodiode, 200 random layouts")
    rng = np.random.default_rng(2)
    base = share(n=20000)
    for name, side, vert in (("printed as is, 0.25 mm spread", 0.25, 0.25), ("after centring the cell, 0.1 mm", 0.1, 0.25)):
        got = [share(vertex=14.3 + rng.normal(0, vert * 0.6), side=rng.normal(0, side), detector=17 + rng.normal(0, 0.2), n=4000)
               for _ in range(200)]
        print("   %-34s perfect %.0f%%, typical %.0f%%, worst 1 in 20 %.0f%%" % (name, base, np.median(got), np.percentile(got, 5)))

    print("\n6. Throat in front of the photodiode")
    throat = [(7.5, 5.4), (9.0, 4.8), (12.0, 3.8), (12.6, 3.8)]            # distance from jet, radius, mm
    for name, kw in (("aligned", {}), ("mirror 0.3 mm to the side", {"side": 0.3}), ("mirror 0.5 mm near", {"vertex": 13.8})):
        print("   %-28s light kept %.1f%% without, %.1f%% with the throat" % (name, share(**kw), share(throat=throat, **kw)))
    view = min((1.325 + r) / (17 - d) for d, r in throat)
    print("   the photodiode's widest view meets the chamber wall %.1f mm past the beam line; the beam holes end at 3.0 mm"
          % ((13.5 + 1.325) / view - 17))

    print("\n7. Light sheet sideways from the air jet, one standard deviation, mm")
    parts = {"laser pointing in its holder, 5 mrad (assumed)": 0.005 * 61, "sleeve sitting askew in its bore": 0.1 / 28 * 61 / 1.7,
             "bore and nozzle hole positions": 0.1, "nozzle clearance in its hole": 0.06}
    for k, v in parts.items():
        print("   %-48s %.2f" % (k, v))
    print("   together, as assembled %.2f. The slanted screws are there to bring it within 0.1." % np.sqrt(sum(v**2 for v in parts.values())))
    clear = 0.3
    print("   screws can move the light about +-%.1f mm at the jet; 1/16 turn moves it %.2f mm" % (clear / 19.5 * 66.5, 0.5 / 16 * 66.5 / 19.5))
